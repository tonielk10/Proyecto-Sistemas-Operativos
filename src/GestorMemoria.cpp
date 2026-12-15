// GestorMemoria.cpp - Implementacion thread-safe de GestorMemoria.
// Dependencias: GestorMemoria.h
#include "GestorMemoria.h"

GestorMemoria::GestorMemoria() : rng_(std::random_device{}()) {
    pthread_mutex_init(&mutex_, nullptr);
    inicializar_marcos();
}

GestorMemoria::GestorMemoria(unsigned int semilla) : rng_(semilla) {
    pthread_mutex_init(&mutex_, nullptr);
    inicializar_marcos();
}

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

bool GestorMemoria::obtener_snapshot_tabla(int pid, TablaPaginas& out) const {
    Cerrojo lock(mutex_);
    auto it = tablas_.find(pid);
    if (it == tablas_.end()) {
        return false;
    }
    out = it->second;
    return true;
}

SnapshotHistorial GestorMemoria::obtener_snapshot_historial() const {
    Cerrojo lock(mutex_);
    SnapshotHistorial snap;
    snap.eventos = eventos_;
    snap.resumen = resumen_;
    return snap;
}
