/**
 * @file GestorMemoria.cpp
 * @brief Implementacion thread-safe de GestorMemoria.
 *
 * Todos los metodos publicos protegen el estado interno (marcos_, tablas_, eventos_,
 * resumen_, rng_) mediante Cerrojo sobre mutex_, sin adquirir locks de otros modulos.
 * Dependencias: GestorMemoria.h
 */
#include "GestorMemoria.h"

/** @brief Inicializa los 8 marcos en FREE, mutex_ y RNG con entropia del sistema. */
GestorMemoria::GestorMemoria() : rng_(std::random_device{}()) {
    pthread_mutex_init(&mutex_, nullptr);
    inicializar_marcos();
}

/**
 * @brief Inicializa los 8 marcos en FREE, mutex_ y RNG con semilla fija.
 * @param semilla Semilla determinista para generar referencias reproducibles.
 */
GestorMemoria::GestorMemoria(unsigned int semilla) : rng_(semilla) {
    pthread_mutex_init(&mutex_, nullptr);
    inicializar_marcos();
}

/** @brief Destruye el mutex POSIX de GestorMemoria. */
GestorMemoria::~GestorMemoria() {
    pthread_mutex_destroy(&mutex_);
}

void GestorMemoria::inicializar_marcos() {
    for (int i = 0; i < TOTAL_MARCOS; ++i) {
        marcos_[static_cast<std::size_t>(i)] = MarcoFisico{i, false, -1, -1};
    }
}

std::vector<int> GestorMemoria::generar_secuencia_referencias(int burst_time, int total_paginas) {
    std::uniform_int_distribution<int> dist(0, total_paginas - 1);
    std::vector<int> secuencia;
    secuencia.reserve(static_cast<std::size_t>(burst_time));
    for (int i = 0; i < burst_time; ++i) {
        secuencia.push_back(dist(rng_));
    }
    return secuencia;
}

/**
 * @brief Registra un proceso generando burst_time referencias aleatorias de pagina.
 * @param pid Identificador del proceso (> 0).
 * @param nombre Nombre del proceso.
 * @param burst_time Numero de accesos/ticks (> 0).
 * @param tam_kb Tamano en KB dentro de [TAM_KB_MIN, TAM_KB_MAX].
 * @return true si fue registrado bajo mutex_; false si hubo datos invalidos o PID duplicado.
 */
bool GestorMemoria::registrar_proceso(int pid,
                                      const std::string& nombre,
                                      int burst_time,
                                      int tam_kb) {
    if (pid <= 0 || burst_time <= 0 || tam_kb < TAM_KB_MIN || tam_kb > TAM_KB_MAX) {
        return false;
    }

    Cerrojo lock(mutex_);
    if (tablas_.find(pid) != tablas_.end()) {
        return false;
    }

    TablaPaginas tabla(pid, nombre, tam_kb);
    tabla.secuencia_referencias = generar_secuencia_referencias(burst_time, tabla.total_paginas);
    tablas_.emplace(pid, std::move(tabla));
    return true;
}

/**
 * @brief Registra un proceso con secuencia explicita de referencias bajo mutex_.
 * @param pid Identificador del proceso (> 0).
 * @param nombre Nombre del proceso.
 * @param tam_kb Tamano en KB dentro de [TAM_KB_MIN, TAM_KB_MAX].
 * @param secuencia_explicita Secuencia no vacia con paginas en [0, total_paginas - 1].
 * @return true si fue registrado; false si la validacion falla o el PID ya existe.
 */
bool GestorMemoria::registrar_proceso(int pid,
                                      const std::string& nombre,
                                      int tam_kb,
                                      const std::vector<int>& secuencia_explicita) {
    if (pid <= 0 || tam_kb < TAM_KB_MIN || tam_kb > TAM_KB_MAX || secuencia_explicita.empty()) {
        return false;
    }

    const int total_paginas = calcular_total_paginas(tam_kb);
    for (int pagina : secuencia_explicita) {
        if (pagina < 0 || pagina >= total_paginas) {
            return false;
        }
    }

    Cerrojo lock(mutex_);
    if (tablas_.find(pid) != tablas_.end()) {
        return false;
    }

    TablaPaginas tabla(pid, nombre, tam_kb);
    tabla.secuencia_referencias = secuencia_explicita;
    tablas_.emplace(pid, std::move(tabla));
    return true;
}

/**
 * @brief Ejecuta un acceso a memoria de la MMU bajo mutex_ aplicando FIFO o LRU.
 * @param pid PID del proceso solicitante.
 * @param indice_ref Indice en secuencia_referencias.
 * @param tick_evento Tick del evento para historial y marcas temporales.
 * @param politica Politica de reemplazo activa (FIFO o LRU).
 * @param evento_out Puntero opcional para recibir copia del EventoMemoria generado.
 * @return true si el acceso se proceso; false sin mutar estado si los indices/PID son invalidos.
 */
bool GestorMemoria::acceder_pagina(int pid,
                                   int indice_ref,
                                   int tick_evento,
                                   PoliticaReemplazo politica,
                                   EventoMemoria* evento_out) {
    Cerrojo lock(mutex_);

    auto it = tablas_.find(pid);
    if (it == tablas_.end()) {
        return false;
    }

    TablaPaginas& tabla = it->second;
    if (indice_ref < 0 ||
        static_cast<std::size_t>(indice_ref) >= tabla.secuencia_referencias.size()) {
        return false;
    }

    const int pagina = tabla.secuencia_referencias[static_cast<std::size_t>(indice_ref)];
    if (pagina < 0 || pagina >= tabla.total_paginas ||
        static_cast<std::size_t>(pagina) >= tabla.entradas.size()) {
        return false;
    }

    EntradaPagina& entrada = tabla.entradas[static_cast<std::size_t>(pagina)];
    EventoMemoria evento;
    evento.tick = tick_evento;
    evento.pid = pid;
    evento.nombre_proceso = tabla.nombre_proceso;
    evento.pagina_solicitada = pagina;
    evento.politica_usada = politica;

    ++resumen_.total_referencias;

    if (entrada.presente) {
        entrada.tick_ultimo_uso = tick_evento;
        ++resumen_.total_hits;
        evento.tipo = TipoEventoMemoria::PAGE_HIT;
        evento.marco_asignado = entrada.marco_fisico;
        evento.pagina_victima = -1;
    } else {
        ++resumen_.total_faults;
        const int marco_libre =
            (tabla.marcos_asignados < MAX_MARCOS_POR_PROCESO) ? buscar_marco_libre() : -1;

        if (marco_libre != -1) {
            MarcoFisico& marco = marcos_[static_cast<std::size_t>(marco_libre)];
            marco.ocupado = true;
            marco.pid = pid;
            marco.pagina_logica = pagina;

            entrada.presente = true;
            entrada.marco_fisico = marco_libre;
            entrada.tick_carga = tick_evento;
            entrada.tick_ultimo_uso = tick_evento;

            ++tabla.marcos_asignados;
            evento.tipo = TipoEventoMemoria::PAGE_FAULT_ASIGNACION;
            evento.marco_asignado = marco_libre;
            evento.pagina_victima = -1;
        } else {
            const int idx_victima = (tabla.marcos_asignados > 0)
                                        ? seleccionar_victima_local(tabla, politica)
                                        : -1;
            if (idx_victima >= 0) {
                EntradaPagina& victima = tabla.entradas[static_cast<std::size_t>(idx_victima)];
                const int marco_reusado = victima.marco_fisico;
                const int pagina_victima = victima.pagina_logica;

                victima.presente = false;
                victima.marco_fisico = -1;

                MarcoFisico& marco = marcos_[static_cast<std::size_t>(marco_reusado)];
                marco.ocupado = true;
                marco.pid = pid;
                marco.pagina_logica = pagina;

                entrada.presente = true;
                entrada.marco_fisico = marco_reusado;
                entrada.tick_carga = tick_evento;
                entrada.tick_ultimo_uso = tick_evento;

                ++resumen_.total_reemplazos;
                evento.tipo = TipoEventoMemoria::PAGE_FAULT_REEMPLAZO;
                evento.marco_asignado = marco_reusado;
                evento.pagina_victima = pagina_victima;
            } else {
                evento.tipo = TipoEventoMemoria::PAGE_FAULT_SIN_MARCO;
                evento.marco_asignado = -1;
                evento.pagina_victima = -1;
            }
        }
    }

    eventos_.push_back(evento);
    if (evento_out != nullptr) {
        *evento_out = evento;
    }
    return true;
}

int GestorMemoria::buscar_marco_libre() const {
    for (int i = 0; i < TOTAL_MARCOS; ++i) {
        if (!marcos_[static_cast<std::size_t>(i)].ocupado) {
            return i;
        }
    }
    return -1;
}

int GestorMemoria::seleccionar_victima_local(const TablaPaginas& tabla,
                                             PoliticaReemplazo politica) const {
    int idx_victima = -1;
    for (std::size_t i = 0; i < tabla.entradas.size(); ++i) {
        const EntradaPagina& e = tabla.entradas[i];
        if (!e.presente) {
            continue;
        }
        if (idx_victima == -1) {
            idx_victima = static_cast<int>(i);
            continue;
        }
        const EntradaPagina& actual = tabla.entradas[static_cast<std::size_t>(idx_victima)];
        const int metric_e =
            (politica == PoliticaReemplazo::FIFO) ? e.tick_carga : e.tick_ultimo_uso;
        const int metric_actual =
            (politica == PoliticaReemplazo::FIFO) ? actual.tick_carga : actual.tick_ultimo_uso;
        if (metric_e < metric_actual ||
            (metric_e == metric_actual && e.pagina_logica < actual.pagina_logica)) {
            idx_victima = static_cast<int>(i);
        }
    }
    return idx_victima;
}

/**
 * @brief Libera bajo mutex_ todos los marcos ocupados por pid manteniendo su secuencia.
 * @param pid PID cuyos marcos deben liberarse.
 */
void GestorMemoria::liberar_proceso(int pid) {
    Cerrojo lock(mutex_);

    for (MarcoFisico& marco : marcos_) {
        if (marco.ocupado && marco.pid == pid) {
            marco.ocupado = false;
            marco.pid = -1;
            marco.pagina_logica = -1;
        }
    }

    auto it = tablas_.find(pid);
    if (it == tablas_.end()) {
        return;
    }

    TablaPaginas& tabla = it->second;
    for (EntradaPagina& entrada : tabla.entradas) {
        entrada.presente = false;
        entrada.marco_fisico = -1;
    }
    tabla.marcos_asignados = 0;
}

/**
 * @brief Devuelve bajo mutex_ una copia consistente de los 8 marcos de RAM.
 * @return SnapshotRam con marcos y conteo de ocupados.
 */
SnapshotRam GestorMemoria::obtener_snapshot_ram() const {
    Cerrojo lock(mutex_);
    SnapshotRam snap;
    snap.marcos = marcos_;
    int ocupados = 0;
    for (const MarcoFisico& marco : marcos_) {
        if (marco.ocupado) {
            ++ocupados;
        }
    }
    snap.marcos_ocupados = ocupados;
    return snap;
}

/**
 * @brief Copia en out la TablaPaginas de pid bajo mutex_.
 * @param pid PID consultado.
 * @param out Destino de la copia si el PID existe.
 * @return true si pid existe; false en caso contrario.
 */
bool GestorMemoria::obtener_snapshot_tabla(int pid, TablaPaginas& out) const {
    Cerrojo lock(mutex_);
    auto it = tablas_.find(pid);
    if (it == tablas_.end()) {
        return false;
    }
    out = it->second;
    return true;
}

/**
 * @brief Devuelve bajo mutex_ una copia consistente del historial y resumen de memoria.
 * @return SnapshotHistorial con eventos y metricas acumuladas.
 */
SnapshotHistorial GestorMemoria::obtener_snapshot_historial() const {
    Cerrojo lock(mutex_);
    SnapshotHistorial snap;
    snap.eventos = eventos_;
    snap.resumen = resumen_;
    return snap;
}
