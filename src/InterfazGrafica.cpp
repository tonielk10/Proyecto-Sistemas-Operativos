// InterfazGrafica.cpp - GUI Suizo Editorial (1B) con Dear ImGui (GLFW + OpenGL3).
// Regla de sincronizacion: nunca retiene ningun mutex durante render/swap; toma snapshots
// por copia al inicio de cada frame y delega toda mutacion a los modulos del nucleo.

#include "../include/InterfazGrafica.h"
#include "../include/Cerrojo.h"
#include "../include/ConstantesMemoria.h"
#include "../include/ContextoCli.h"
#include "../include/ParserEntero.h"
#include "../include/Traza.h"
#include "../include/ValidadorNombre.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#ifdef HABILITAR_GUI

#include <ctime>
#include <dirent.h>
#include <sys/stat.h>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include <GLFW/glfw3.h>

namespace {

// --- Paleta Suiza Editorial (1B) ---
constexpr ImVec4 COL_PAPEL         = ImVec4(0.957f, 0.945f, 0.918f, 1.0f); // #F4F1EA
constexpr ImVec4 COL_PANEL         = ImVec4(0.980f, 0.973f, 0.953f, 1.0f); // #FAF8F3
constexpr ImVec4 COL_TINTA         = ImVec4(0.078f, 0.078f, 0.078f, 1.0f); // #141414
constexpr ImVec4 COL_SECUNDARIO    = ImVec4(0.361f, 0.353f, 0.329f, 1.0f); // #5C5A54
constexpr ImVec4 COL_FREE_BG       = ImVec4(0.886f, 0.875f, 0.843f, 1.0f); // #E2DFD7
constexpr ImVec4 COL_FREE_TXT      = ImVec4(0.431f, 0.420f, 0.388f, 1.0f); // #6E6B63
constexpr ImVec4 COL_NARANJA       = ImVec4(0.949f, 0.267f, 0.020f, 1.0f); // #F24405
constexpr ImVec4 COL_NARANJA_HOV   = ImVec4(0.851f, 0.231f, 0.016f, 1.0f); // #D93B04
constexpr ImVec4 COL_OK            = ImVec4(0.106f, 0.498f, 0.298f, 1.0f); // #1B7F4C
constexpr ImVec4 COL_WARN          = ImVec4(0.851f, 0.467f, 0.024f, 1.0f); // #D97706
constexpr ImVec4 COL_ERR           = ImVec4(0.851f, 0.176f, 0.125f, 1.0f); // #D92D20

struct ColorPid {
    ImU32 fondo;
    ImU32 texto;
    ImVec4 vec_fondo;
};

ColorPid colorParaPid(int pid) {
    static const ColorPid PALETA[6] = {
        {IM_COL32(242, 68, 5, 255),   IM_COL32(20, 20, 20, 255),   ImVec4(0.949f, 0.267f, 0.020f, 1.0f)}, // Naranja
        {IM_COL32(0, 71, 171, 255),   IM_COL32(255, 255, 255, 255), ImVec4(0.000f, 0.278f, 0.671f, 1.0f)}, // Azul Cobalto
        {IM_COL32(217, 155, 0, 255),  IM_COL32(20, 20, 20, 255),   ImVec4(0.851f, 0.608f, 0.000f, 1.0f)}, // Ocre
        {IM_COL32(15, 106, 84, 255),  IM_COL32(255, 255, 255, 255), ImVec4(0.059f, 0.416f, 0.329f, 1.0f)}, // Verde Abeto
        {IM_COL32(196, 30, 58, 255),  IM_COL32(255, 255, 255, 255), ImVec4(0.769f, 0.118f, 0.227f, 1.0f)}, // Carmesi
        {IM_COL32(74, 63, 85, 255),   IM_COL32(255, 255, 255, 255), ImVec4(0.290f, 0.247f, 0.333f, 1.0f)}  // Ciruela
    };
    int idx = (pid > 0) ? ((pid - 1) % 6) : 0;
    return PALETA[idx];
}

enum class NivelBanner { NINGUNO, OK, INFO, ERROR };

struct EstadoGuiLocal {
    // Politicas sincronizadas
    int cpu_idx = 0; // 0 = RR, 1 = SRTF
    int repl_idx = 0; // 0 = FIFO, 1 = LRU
    char quantum_buf[16] = "2";
    char speed_buf[16] = "1000";

    // Crear proceso
    char nombre_buf[64] = "Proc_A";
    char burst_buf[16] = "5";
    char tam_buf[16] = "32";
    int prio = 3;
    int contador_sugerido = 1;

    // Cargar lote
    std::vector<std::string> archivos_workload;
    int workload_idx = 0;
    char ruta_lote_buf[256] = "workloads/prueba_mem.txt";

    // Seleccion y feedback
    int pid_seleccionado = 0;
    NivelBanner nivel_banner = NivelBanner::NINGUNO;
    std::string texto_banner;

    // Animacion de destello en marcos
    int ultimo_total_eventos = 0;
    int marco_destello = -1;
    ImU32 color_destello = 0;
    double tiempo_destello_fin = 0.0;

    // Auto-scroll Gantt
    int ultimo_reloj_gantt = -1;
};

void ponerBanner(EstadoGuiLocal& st, NivelBanner nivel, const std::string& msg) {
    st.nivel_banner = nivel;
    st.texto_banner = msg;
}

bool existeArchivo(const char* ruta) {
    struct stat info;
    return stat(ruta, &info) == 0 && S_ISREG(info.st_mode);
}

std::vector<std::string> listarWorkloads() {
    std::vector<std::string> lista;
    DIR* dir = opendir("workloads");
    if (!dir) return lista;
    struct dirent* ent = nullptr;
    while ((ent = readdir(dir)) != nullptr) {
        std::string nombre(ent->d_name);
        if (nombre.size() > 4 && nombre.substr(nombre.size() - 4) == ".txt") {
            lista.push_back("workloads/" + nombre);
        }
    }
    closedir(dir);
    std::sort(lista.begin(), lista.end());
    return lista;
}

void aplicarEstiloSuizo() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 0.0f;
    s.ChildRounding = 0.0f;
    s.FrameRounding = 0.0f;
    s.PopupRounding = 0.0f;
    s.ScrollbarRounding = 0.0f;
    s.GrabRounding = 0.0f;
    s.TabRounding = 0.0f;

    s.WindowBorderSize = 0.0f;
    s.ChildBorderSize = 1.0f;
    s.PopupBorderSize = 1.0f;
    s.FrameBorderSize = 1.0f;

    s.WindowPadding = ImVec2(10.0f, 10.0f);
    s.FramePadding = ImVec2(8.0f, 5.0f);
    s.ItemSpacing = ImVec2(8.0f, 6.0f);
    s.ScrollbarSize = 11.0f;

    ImVec4* c = s.Colors;
    c[ImGuiCol_Text]                 = COL_TINTA;
    c[ImGuiCol_TextDisabled]         = COL_SECUNDARIO;
    c[ImGuiCol_WindowBg]             = COL_PAPEL;
    c[ImGuiCol_ChildBg]              = COL_PANEL;
    c[ImGuiCol_PopupBg]              = COL_PANEL;
    c[ImGuiCol_Border]               = COL_TINTA;
    c[ImGuiCol_BorderShadow]         = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg]              = COL_PANEL;
    c[ImGuiCol_FrameBgHovered]       = COL_FREE_BG;
    c[ImGuiCol_FrameBgActive]        = COL_FREE_BG;
    c[ImGuiCol_Button]               = COL_PANEL;
    c[ImGuiCol_ButtonHovered]        = COL_FREE_BG;
    c[ImGuiCol_ButtonActive]         = COL_TINTA;
    c[ImGuiCol_Header]               = COL_FREE_BG;
    c[ImGuiCol_HeaderHovered]        = COL_FREE_BG;
    c[ImGuiCol_HeaderActive]         = COL_TINTA;
    c[ImGuiCol_TableHeaderBg]        = COL_FREE_BG;
    c[ImGuiCol_TableBorderStrong]    = COL_TINTA;
    c[ImGuiCol_TableBorderLight]     = ImVec4(0.75f, 0.73f, 0.69f, 1.0f);
    c[ImGuiCol_TableRowBg]           = COL_PANEL;
    c[ImGuiCol_TableRowBgAlt]        = COL_PAPEL;
    c[ImGuiCol_ScrollbarBg]          = COL_PAPEL;
    c[ImGuiCol_ScrollbarGrab]        = COL_SECUNDARIO;
    c[ImGuiCol_ScrollbarGrabHovered] = COL_TINTA;
    c[ImGuiCol_ScrollbarGrabActive]  = COL_TINTA;
    c[ImGuiCol_SliderGrab]           = COL_TINTA;
    c[ImGuiCol_SliderGrabActive]     = COL_NARANJA;
    c[ImGuiCol_CheckMark]            = COL_TINTA;
    c[ImGuiCol_NavHighlight]         = COL_NARANJA;
}

struct FuentesGui {
    ImFont* regular = nullptr;
    ImFont* bold = nullptr;
    ImFont* mono = nullptr;
    ImFont* frame_num = nullptr;
};

FuentesGui cargarFuentes() {
    FuentesGui f;
    ImGuiIO& io = ImGui::GetIO();
    static const ImWchar rangos[] = {
        0x0020, 0x00FF, // Basico + Latin-1 (tildes y enie)
        0x2190, 0x21FF, // Flechas
        0
    };

    const char* ruta_reg  = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
    const char* ruta_bold = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf";
    const char* ruta_mono = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf";

    if (existeArchivo(ruta_reg)) {
        f.regular = io.Fonts->AddFontFromFileTTF(ruta_reg, 15.0f, nullptr, rangos);
    } else {
        f.regular = io.Fonts->AddFontDefault();
    }

    if (existeArchivo(ruta_bold)) {
        f.bold = io.Fonts->AddFontFromFileTTF(ruta_bold, 16.0f, nullptr, rangos);
        f.frame_num = io.Fonts->AddFontFromFileTTF(ruta_bold, 30.0f, nullptr, rangos);
    } else {
        f.bold = f.regular;
        f.frame_num = f.regular;
    }

    if (existeArchivo(ruta_mono)) {
        f.mono = io.Fonts->AddFontFromFileTTF(ruta_mono, 14.0f, nullptr, rangos);
    } else {
        f.mono = f.regular;
    }
    return f;
}

std::string textoEventoCorto(const EventoMemoria& ev) {
    std::string tipo;
    switch (ev.tipo) {
        case TipoEventoMemoria::PAGE_HIT:
            tipo = "PAGE HIT";
            break;
        case TipoEventoMemoria::PAGE_FAULT_ASIGNACION:
            tipo = "PAGE FAULT";
            break;
        case TipoEventoMemoria::PAGE_FAULT_REEMPLAZO:
        case TipoEventoMemoria::PAGE_FAULT_REEMPLAZO_GLOBAL:
            tipo = std::string("REEMPLAZO ") + nombrePoliticaReemplazo(ev.politica_usada);
            break;
        case TipoEventoMemoria::PAGE_FAULT_SIN_MARCO:
            tipo = "SIN MARCO";
            break;
    }
    char buf[160];
    if (ev.pagina_victima >= 0) {
        std::snprintf(buf, sizeof(buf), "%s // PID %d Pág %d -> Marco %02d (Sale Pág %d)",
                      tipo.c_str(), ev.pid, ev.pagina_solicitada, ev.marco_asignado, ev.pagina_victima);
    } else if (ev.marco_asignado >= 0) {
        std::snprintf(buf, sizeof(buf), "%s // PID %d Pág %d -> Marco %02d",
                      tipo.c_str(), ev.pid, ev.pagina_solicitada, ev.marco_asignado);
    } else {
        std::snprintf(buf, sizeof(buf), "%s // PID %d Pág %d",
                      tipo.c_str(), ev.pid, ev.pagina_solicitada);
    }
    return std::string(buf);
}

ImU32 colorEvento(TipoEventoMemoria t) {
    switch (t) {
        case TipoEventoMemoria::PAGE_HIT:
            return IM_COL32(27, 127, 76, 255);
        case TipoEventoMemoria::PAGE_FAULT_ASIGNACION:
            return IM_COL32(217, 119, 6, 255);
        case TipoEventoMemoria::PAGE_FAULT_REEMPLAZO:
        case TipoEventoMemoria::PAGE_FAULT_REEMPLAZO_GLOBAL:
        case TipoEventoMemoria::PAGE_FAULT_SIN_MARCO:
            return IM_COL32(217, 45, 32, 255);
    }
    return IM_COL32(20, 20, 20, 255);
}

int calcularNextVictimMarco(const TablaPaginas& tp, PoliticaReemplazo pol) {
    if (tp.marcos_asignados < MAX_MARCOS_POR_PROCESO) return -1;
    int mejor_marco = -1;
    int mejor_tick = 0x7fffffff;
    for (const auto& e : tp.entradas) {
        if (!e.presente || e.marco_fisico < 0) continue;
        int clave = (pol == PoliticaReemplazo::FIFO) ? e.tick_carga : e.tick_ultimo_uso;
        if (clave < mejor_tick) {
            mejor_tick = clave;
            mejor_marco = e.marco_fisico;
        }
    }
    return mejor_marco;
}

void ejecutarCargaLote(ContextoCli& ctx, EstadoGuiLocal& st, const std::string& ruta) {
    struct stat info;
    if (stat(ruta.c_str(), &info) != 0) {
        ponerBanner(st, NivelBanner::ERROR, "[ERROR] El archivo '" + ruta + "' no existe.");
        return;
    }
    if (!S_ISREG(info.st_mode)) {
        ponerBanner(st, NivelBanner::ERROR, "[ERROR] '" + ruta + "' no es un archivo regular.");
        return;
    }
    if (static_cast<long long>(info.st_size) > 10LL * 1024 * 1024) {
        ponerBanner(st, NivelBanner::ERROR, "[ERROR] El archivo supera el tamaño máximo (10 MB).");
        return;
    }
    std::ifstream archivo(ruta);
    if (!archivo) {
        ponerBanner(st, NivelBanner::ERROR, "[ERROR] No se puede leer '" + ruta + "'.");
        return;
    }
    ResultadoTraza traza = parsearTraza(archivo);
    if (!traza.errores.empty()) {
        ponerBanner(st, NivelBanner::ERROR,
                    "[ERROR] Línea " + std::to_string(traza.errores[0].linea) + ": " + traza.errores[0].detalle);
        return;
    }
    if (traza.entradas.empty()) {
        ponerBanner(st, NivelBanner::INFO, "[INFO] El archivo '" + ruta + "' no contiene procesos.");
        return;
    }
    int base = ctx.estado.leer_reloj();
    int primero = 0;
    for (std::size_t i = 0; i < traza.entradas.size(); ++i) {
        const auto& e = traza.entradas[i];
        int pid = ctx.gestor.registrar_llegada_futura(e.nombre, e.burst, e.prioridad, base + e.llegada, e.tam_kb);
        if (pid == -1) {
            ponerBanner(st, NivelBanner::ERROR, "[ERROR] No se pudo registrar '" + e.nombre + "'.");
            return;
        }
        if (i == 0) primero = pid;
    }
    if (st.pid_seleccionado == 0 && primero > 0) st.pid_seleccionado = primero;
    ponerBanner(st, NivelBanner::OK,
                "[OK] Cargados " + std::to_string(traza.entradas.size()) + " proceso(s) desde '" + ruta + "'.");
}

} // namespace

InterfazGrafica::InterfazGrafica(ContextoCli& ctx)
    : ctx_(ctx),
      hilo_(),
      hilo_creado_(false),
      abierta_(false),
      cierre_solicitado_(false),
      captura_pendiente_(false),
      captura_frames_restantes_(0),
      captura_exito_(false),
      pid_solicitado_(0) {
    pthread_mutex_init(&mutex_, nullptr);
    pthread_cond_init(&cond_captura_, nullptr);
}

InterfazGrafica::~InterfazGrafica() {
    detener_y_unir();
    pthread_cond_destroy(&cond_captura_);
    pthread_mutex_destroy(&mutex_);
}

bool InterfazGrafica::abrir() {
    pthread_t previo{};
    bool unir_previo = false;
    {
        Cerrojo c(mutex_);
        if (abierta_) return false;
        if (hilo_creado_) {
            previo = hilo_;
            hilo_creado_ = false;
            unir_previo = true;
        }
    }
    if (unir_previo) pthread_join(previo, nullptr);

    Cerrojo c(mutex_);
    if (abierta_) return false;
    cierre_solicitado_ = false;
    abierta_ = true;
    if (pthread_create(&hilo_, nullptr, &InterfazGrafica::punto_entrada, this) != 0) {
        abierta_ = false;
        return false;
    }
    hilo_creado_ = true;
    return true;
}

void InterfazGrafica::solicitar_cierre() {
    Cerrojo c(mutex_);
    cierre_solicitado_ = true;
}

void InterfazGrafica::detener_y_unir() {
    pthread_t h{};
    bool unir = false;
    {
        Cerrojo c(mutex_);
        cierre_solicitado_ = true;
        if (hilo_creado_) {
            h = hilo_;
            hilo_creado_ = false;
            unir = true;
        }
    }
    if (unir) pthread_join(h, nullptr);
}

bool InterfazGrafica::esta_abierta() const {
    Cerrojo c(mutex_);
    return abierta_;
}

void InterfazGrafica::seleccionar_pid(int pid) {
    Cerrojo c(mutex_);
    pid_solicitado_ = pid;
}

bool InterfazGrafica::capturar_siguiente_frame(const std::string& ruta_ppm, int frames_espera, int timeout_ms) {
    pthread_mutex_lock(&mutex_);
    if (!abierta_) {
        pthread_mutex_unlock(&mutex_);
        return false;
    }
    captura_ruta_ = ruta_ppm;
    captura_frames_restantes_ = std::max(1, frames_espera);
    captura_exito_ = false;
    captura_pendiente_ = true;

    struct timespec ts{};
    clock_gettime(CLOCK_REALTIME, &ts);
    long add_ns = static_cast<long>(std::max(100, timeout_ms)) * 1000000L;
    ts.tv_sec += add_ns / 1000000000L;
    ts.tv_nsec += add_ns % 1000000000L;
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec += 1;
        ts.tv_nsec -= 1000000000L;
    }

    int rc = 0;
    while (captura_pendiente_ && abierta_ && rc == 0) {
        rc = pthread_cond_timedwait(&cond_captura_, &mutex_, &ts);
    }
    bool ok = !captura_pendiente_ && captura_exito_;
    if (captura_pendiente_) {
        captura_pendiente_ = false;
    }
    pthread_mutex_unlock(&mutex_);
    return ok;
}

void* InterfazGrafica::punto_entrada(void* arg) {
    static_cast<InterfazGrafica*>(arg)->bucle_gui();
    return nullptr;
}

void InterfazGrafica::bucle_gui() {
    if (!glfwInit()) {
        Cerrojo c(mutex_);
        abierta_ = false;
        captura_pendiente_ = false;
        captura_exito_ = false;
        pthread_cond_broadcast(&cond_captura_);
        return;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_MAXIMIZED, GLFW_TRUE);

    GLFWwindow* win = glfwCreateWindow(1440, 900, "MMU // 64 KB — Simulador de Kernel", nullptr, nullptr);
    if (!win) {
        glfwTerminate();
        Cerrojo c(mutex_);
        abierta_ = false;
        captura_pendiente_ = false;
        captura_exito_ = false;
        pthread_cond_broadcast(&cond_captura_);
        return;
    }
    glfwSetWindowSizeLimits(win, 1100, 680, GLFW_DONT_CARE, GLFW_DONT_CARE);
    glfwMakeContextCurrent(win);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    aplicarEstiloSuizo();
    FuentesGui fuentes = cargarFuentes();

    ImGui_ImplGlfw_InitForOpenGL(win, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    EstadoGuiLocal st;
    st.archivos_workload = listarWorkloads();
    for (std::size_t i = 0; i < st.archivos_workload.size(); ++i) {
        if (st.archivos_workload[i] == "workloads/prueba_mem.txt") {
            st.workload_idx = static_cast<int>(i);
            std::snprintf(st.ruta_lote_buf, sizeof(st.ruta_lote_buf), "%s", st.archivos_workload[i].c_str());
            break;
        }
    }

    while (!glfwWindowShouldClose(win)) {
        {
            Cerrojo c(mutex_);
            if (cierre_solicitado_) glfwSetWindowShouldClose(win, GLFW_TRUE);
            if (pid_solicitado_ > 0) {
                st.pid_seleccionado = pid_solicitado_;
                pid_solicitado_ = 0;
            }
        }
        glfwPollEvents();

        // --- 1. Snapshots por copia sin retener mutex durante el render ---
        const ConfigTick cfg = ctx_.estado.leer_config();
        const int reloj = ctx_.estado.leer_reloj();
        const bool pausado = ctx_.estado.esta_pausado();
        const std::vector<PCB> procesos = ctx_.tabla.listar();
        const SnapshotRam ram = ctx_.memoria.obtener_snapshot_ram();
        const SnapshotHistorial hist = ctx_.memoria.obtener_snapshot_historial();
        const std::vector<SegmentoGantt> gantt =
            ctx_.gantt ? ctx_.gantt->segmentos() : std::vector<SegmentoGantt>{};

        // Sincronizar dropdowns con el estado real del simulador
        st.cpu_idx = (cfg.politica == Politica::SRTF) ? 1 : 0;
        st.repl_idx = (cfg.politica_memoria == PoliticaReemplazo::LRU) ? 1 : 0;

        // Auto-seleccionar proceso RUNNING o primero si no hay seleccion
        if (st.pid_seleccionado == 0 && !procesos.empty()) {
            for (const auto& p : procesos) {
                if (p.estado == EstadoProceso::RUNNING) {
                    st.pid_seleccionado = p.PID;
                    break;
                }
            }
            if (st.pid_seleccionado == 0) st.pid_seleccionado = procesos.front().PID;
        }

        TablaPaginas tp_sel;
        bool tiene_tp_sel = (st.pid_seleccionado > 0) &&
                            ctx_.memoria.obtener_snapshot_tabla(st.pid_seleccionado, tp_sel);

        // Detectar nuevo evento de memoria para destello animado
        const double ahora = glfwGetTime();
        if (static_cast<int>(hist.eventos.size()) > st.ultimo_total_eventos && !hist.eventos.empty()) {
            const auto& ev = hist.eventos.back();
            st.ultimo_total_eventos = static_cast<int>(hist.eventos.size());
            if (ev.marco_asignado >= 0) {
                st.marco_destello = ev.marco_asignado;
                st.color_destello = colorEvento(ev.tipo);
                st.tiempo_destello_fin = ahora + 0.8;
            }
        }

        // --- 2. Frame ImGui ---
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->Pos);
        ImGui::SetNextWindowSize(vp->Size);
        ImGuiWindowFlags root_flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                      ImGuiWindowFlags_NoBringToFrontOnFocus |
                                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::Begin("Root1B", nullptr, root_flags);
        ImGui::PopStyleVar();

        const float W = vp->Size.x;
        const float H = vp->Size.y;
        const float top_h = 68.0f;
        const float rail_w = std::max(290.0f, std::min(340.0f, W * 0.24f));

        // ================= BARRA SUPERIOR =================
        ImGui::BeginChild("TopBar", ImVec2(W, top_h), true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        {
            ImGui::SetCursorPos(ImVec2(14, 10));
            ImGui::PushFont(fuentes.bold);
            ImGui::Text("MMU // 64 KB");
            ImGui::PopFont();
            ImGui::SetCursorPos(ImVec2(14, 34));
            ImGui::TextColored(COL_SECUNDARIO, "KERNEL MEMORY MANAGEMENT UNIT");

            // Centro: TICK N + barra segmentada 8 bloques
            const float center_x = rail_w + 20.0f;
            ImGui::SetCursorPos(ImVec2(center_x, 8));
            ImGui::PushFont(fuentes.bold);
            ImGui::Text("TICK %d", reloj);
            ImGui::PopFont();
            ImGui::SameLine(0, 16);
            ImGui::Text("%d/8 (%.1f%%)", ram.marcos_ocupados, ram.porcentaje_ocupacion());

            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 win_pos = ImGui::GetWindowPos();
            float bx = win_pos.x + center_x;
            float by = win_pos.y + 38.0f;
            for (int i = 0; i < TOTAL_MARCOS; ++i) {
                ImVec2 p0(bx + i * 24.0f, by);
                ImVec2 p1(p0.x + 20.0f, p0.y + 14.0f);
                if (ram.marcos[i].ocupado) {
                    dl->AddRectFilled(p0, p1, IM_COL32(20, 20, 20, 255));
                } else {
                    dl->AddRectFilled(p0, p1, IM_COL32(250, 248, 243, 255));
                }
                dl->AddRect(p0, p1, IM_COL32(20, 20, 20, 255));
            }

            // Derecha: PLAY / PAUSE / STEP >| | [ X ]
            const float btn_w = 88.0f;
            const float close_w = 36.0f;
            const float close_h = 32.0f;
            const float div_gap = 10.0f;
            const float right_x = W - (btn_w * 3.0f + 16.0f + div_gap * 2.0f + close_w + 18.0f);
            ImGui::SetCursorPos(ImVec2(right_x, 16));

            if (!pausado) {
                ImGui::PushStyleColor(ImGuiCol_Button, COL_TINTA);
                ImGui::PushStyleColor(ImGuiCol_Text, COL_PANEL);
            }
            if (ImGui::Button("PLAY", ImVec2(btn_w, 34))) {
                if (pausado) ctx_.estado.iniciar();
            }
            if (!pausado) ImGui::PopStyleColor(2);

            ImGui::SameLine();
            if (pausado) {
                ImGui::PushStyleColor(ImGuiCol_Button, COL_TINTA);
                ImGui::PushStyleColor(ImGuiCol_Text, COL_PANEL);
            }
            if (ImGui::Button("PAUSE", ImVec2(btn_w, 34))) {
                if (!pausado) ctx_.estado.pausar();
            }
            if (pausado) ImGui::PopStyleColor(2);

            ImGui::SameLine();
            ImGui::BeginDisabled(!pausado);
            if (ImGui::Button("STEP >|", ImVec2(btn_w, 34))) {
                bool hay_activos = ctx_.llegadas.hay_pendientes();
                if (!hay_activos) {
                    for (const auto& p : procesos) {
                        if (p.estado != EstadoProceso::TERMINATED) {
                            hay_activos = true;
                            break;
                        }
                    }
                }
                if (!hay_activos) {
                    ponerBanner(st, NivelBanner::INFO, "[INFO] No hay procesos pendientes para ejecutar.");
                } else {
                    ctx_.estado.solicitar_paso();
                }
            }
            ImGui::EndDisabled();
            if (!pausado && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                ImGui::SetTooltip("Pausa la simulación para avanzar paso a paso");
            }

            // Divisor vertical 1px en #141414 y botón de cierre [ X ]
            ImGui::SameLine(0.0f, div_gap);
            const ImVec2 div_pos = ImGui::GetCursorScreenPos();
            dl->AddLine(ImVec2(div_pos.x, div_pos.y + 1.0f),
                        ImVec2(div_pos.x, div_pos.y + 33.0f),
                        IM_COL32(20, 20, 20, 255), 1.0f);
            ImGui::Dummy(ImVec2(1.0f, 34.0f));
            ImGui::SameLine(0.0f, div_gap);
            ImGui::SetCursorPosY(17.0f);

            const ImVec2 close_pos = ImGui::GetCursorScreenPos();
            const bool close_hov = ImGui::IsMouseHoveringRect(
                close_pos, ImVec2(close_pos.x + close_w, close_pos.y + close_h));
            ImGui::PushStyleColor(ImGuiCol_Button, COL_PANEL);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, COL_ERR);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, COL_ERR);
            ImGui::PushStyleColor(ImGuiCol_Text, close_hov ? ImVec4(1.0f, 1.0f, 1.0f, 1.0f) : COL_TINTA);
            if (ImGui::Button("X##close_gui", ImVec2(close_w, close_h))) {
                glfwSetWindowShouldClose(win, GLFW_TRUE);
            }
            ImGui::PopStyleColor(4);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Cerrar ventana gráfica (puedes reabrirla con 'gui')");
            }
        }
        ImGui::EndChild();

        // ================= CUERPO PRINCIPAL =================
        const float body_h = H - top_h;
        ImGui::SetCursorPos(ImVec2(0, top_h));

        // --- RIEL IZQUIERDO ---
        ImGui::BeginChild("LeftRail", ImVec2(rail_w, body_h), true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        {
            ImGui::PushFont(fuentes.bold);
            ImGui::Text("POLÍTICAS");
            ImGui::PopFont();
            ImGui::Separator();

            const char* cpus[] = {"RR", "SRTF"};
            if (ImGui::Combo("CPU", &st.cpu_idx, cpus, 2)) {
                Politica nueva = (st.cpu_idx == 1) ? Politica::SRTF : Politica::RR;
                ctx_.estado.set_politica(nueva, cfg.quantum);
            }

            if (st.cpu_idx == 0) {
                ImGui::SetNextItemWidth(90.0f);
                if (ImGui::InputText("Quantum", st.quantum_buf, sizeof(st.quantum_buf),
                                     ImGuiInputTextFlags_CharsDecimal | ImGuiInputTextFlags_EnterReturnsTrue)) {
                    long q = 0;
                    if (parsearEntero(st.quantum_buf, 1, 1000, q) == ResultadoParseo::OK) {
                        ctx_.estado.set_politica(Politica::RR, static_cast<int>(q));
                    } else {
                        ponerBanner(st, NivelBanner::ERROR, "[ERROR] Quantum debe estar entre 1 y 1000.");
                        std::snprintf(st.quantum_buf, sizeof(st.quantum_buf), "%d", cfg.quantum);
                    }
                }
                ImGui::SameLine();
                if (ImGui::Button("-##q") && cfg.quantum > 1) {
                    ctx_.estado.set_politica(Politica::RR, cfg.quantum - 1);
                    std::snprintf(st.quantum_buf, sizeof(st.quantum_buf), "%d", cfg.quantum - 1);
                }
                ImGui::SameLine();
                if (ImGui::Button("+##q") && cfg.quantum < 1000) {
                    ctx_.estado.set_politica(Politica::RR, cfg.quantum + 1);
                    std::snprintf(st.quantum_buf, sizeof(st.quantum_buf), "%d", cfg.quantum + 1);
                }
            } else {
                ImGui::TextColored(COL_SECUNDARIO, "Quantum: N/A (SRTF)");
            }

            const char* repls[] = {"FIFO", "LRU"};
            if (ImGui::Combo("Reemplazo", &st.repl_idx, repls, 2)) {
                ctx_.estado.set_politica_reemplazo(
                    st.repl_idx == 1 ? PoliticaReemplazo::LRU : PoliticaReemplazo::FIFO);
            }

            ImGui::SetNextItemWidth(90.0f);
            if (ImGui::InputText("Velocidad (ms)", st.speed_buf, sizeof(st.speed_buf),
                                 ImGuiInputTextFlags_CharsDecimal | ImGuiInputTextFlags_EnterReturnsTrue)) {
                long ms = 0;
                if (parsearEntero(st.speed_buf, 50, 5000, ms) == ResultadoParseo::OK) {
                    ctx_.estado.set_velocidad(static_cast<int>(ms));
                } else {
                    ponerBanner(st, NivelBanner::ERROR, "[ERROR] Velocidad debe estar entre 50 y 5000 ms.");
                    std::snprintf(st.speed_buf, sizeof(st.speed_buf), "%d", cfg.ms_por_tick);
                }
            }

            ImGui::Spacing();
            ImGui::PushFont(fuentes.bold);
            ImGui::Text("CREAR PROCESO");
            ImGui::PopFont();
            ImGui::Separator();

            ImGui::InputTextWithHint("Nombre", "Proc_A", st.nombre_buf, sizeof(st.nombre_buf));
            ImGui::InputText("Burst", st.burst_buf, sizeof(st.burst_buf), ImGuiInputTextFlags_CharsDecimal);
            ImGui::SetNextItemWidth(85.0f);
            ImGui::InputText("Tam KB", st.tam_buf, sizeof(st.tam_buf), ImGuiInputTextFlags_CharsDecimal);
            long tam_preview = 0;
            if (parsearEntero(st.tam_buf, TAM_KB_MIN, TAM_KB_MAX, tam_preview) == ResultadoParseo::OK) {
                ImGui::SameLine();
                ImGui::TextColored(COL_SECUNDARIO, "(= %d págs)", calcular_total_paginas(static_cast<int>(tam_preview)));
            }
            {
                char prio_buf[8];
                std::snprintf(prio_buf, sizeof(prio_buf), "%d", st.prio);
                if (ImGui::Button("-##prio") && st.prio > 1) --st.prio;
                ImGui::SameLine();
                ImGui::SetNextItemWidth(38.0f);
                ImGui::InputText("##prio_val", prio_buf, sizeof(prio_buf), ImGuiInputTextFlags_ReadOnly);
                ImGui::SameLine();
                if (ImGui::Button("+##prio") && st.prio < 5) ++st.prio;
                ImGui::SameLine();
                ImGui::Text("Prio");
            }

            ImGui::PushStyleColor(ImGuiCol_Button, COL_NARANJA);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, COL_NARANJA_HOV);
            ImGui::PushStyleColor(ImGuiCol_Text, COL_PANEL);
            if (ImGui::Button("+ CREAR", ImVec2(-1, 30))) {
                std::string nom(st.nombre_buf);
                long burst = 0, tam = 0;
                if (!nombreValido(nom)) {
                    ponerBanner(st, NivelBanner::ERROR, "[ERROR] Nombre inválido (1-32 chars, sin espacios/comas).");
                } else if (parsearEntero(st.burst_buf, 1, 1000000, burst) != ResultadoParseo::OK) {
                    ponerBanner(st, NivelBanner::ERROR, "[ERROR] Burst debe ser entero entre 1 y 1000000.");
                } else if (parsearEntero(st.tam_buf, TAM_KB_MIN, TAM_KB_MAX, tam) != ResultadoParseo::OK) {
                    ponerBanner(st, NivelBanner::ERROR, "[ERROR] Tam KB debe ser entero entre 1 y 64.");
                } else {
                    int pid = ctx_.gestor.crear_proceso(nom, static_cast<int>(burst), st.prio, static_cast<int>(tam));
                    if (pid > 0) {
                        ponerBanner(st, NivelBanner::OK, "[OK] Proceso '" + nom + "' creado (PID " + std::to_string(pid) + ").");
                        if (st.pid_seleccionado == 0) st.pid_seleccionado = pid;
                        ++st.contador_sugerido;
                        std::snprintf(st.nombre_buf, sizeof(st.nombre_buf), "Proc_%d", st.contador_sugerido);
                    } else {
                        ponerBanner(st, NivelBanner::ERROR, "[ERROR] No se pudo crear el proceso.");
                    }
                }
            }
            ImGui::PopStyleColor(3);

            ImGui::Spacing();
            ImGui::PushFont(fuentes.bold);
            ImGui::Text("CARGAR LOTE");
            ImGui::PopFont();
            ImGui::Separator();

            if (!st.archivos_workload.empty()) {
                const char* preview = st.archivos_workload[st.workload_idx].c_str();
                if (ImGui::BeginCombo("Preset", preview)) {
                    for (int i = 0; i < static_cast<int>(st.archivos_workload.size()); ++i) {
                        bool sel = (i == st.workload_idx);
                        if (ImGui::Selectable(st.archivos_workload[i].c_str(), sel)) {
                            st.workload_idx = i;
                            std::snprintf(st.ruta_lote_buf, sizeof(st.ruta_lote_buf), "%s",
                                          st.archivos_workload[i].c_str());
                        }
                    }
                    ImGui::EndCombo();
                }
            }
            ImGui::InputText("Ruta", st.ruta_lote_buf, sizeof(st.ruta_lote_buf));
            if (ImGui::Button("LOAD", ImVec2(-1, 28))) {
                ejecutarCargaLote(ctx_, st, st.ruta_lote_buf);
            }

            // Banner inline de feedback (sin solapamiento con el botón cerrar)
            if (st.nivel_banner != NivelBanner::NINGUNO) {
                ImGui::Spacing();
                ImVec4 col_b = (st.nivel_banner == NivelBanner::OK) ? COL_OK :
                               (st.nivel_banner == NivelBanner::INFO ? COL_WARN : COL_ERR);
                ImGui::PushStyleColor(ImGuiCol_TableBorderStrong, col_b);
                if (ImGui::BeginTable("BannerTbl", 2,
                                      ImGuiTableFlags_BordersOuter | ImGuiTableFlags_SizingStretchProp)) {
                    ImGui::TableSetupColumn("Msg", ImGuiTableColumnFlags_WidthStretch);
                    ImGui::TableSetupColumn("Close", ImGuiTableColumnFlags_WidthFixed, 26.0f);
                    ImGui::TableNextRow();
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(COL_PANEL));
                    ImGui::TableNextColumn();
                    ImGui::PushStyleColor(ImGuiCol_Text, col_b);
                    ImGui::TextWrapped("%s", st.texto_banner.c_str());
                    ImGui::PopStyleColor();
                    ImGui::TableNextColumn();
                    if (ImGui::SmallButton("x##cerrar_banner")) st.nivel_banner = NivelBanner::NINGUNO;
                    ImGui::EndTable();
                }
                ImGui::PopStyleColor();
            }

            ImGui::Spacing();
            ImGui::PushFont(fuentes.bold);
            ImGui::Text("PROCESOS (PS)");
            ImGui::PopFont();
            ImGui::Separator();

            ImGui::BeginChild("ListaProcesos", ImVec2(-1, -1), false);
            if (ImGui::BeginTable("TblPs", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) {
                ImGui::TableSetupColumn("PID", ImGuiTableColumnFlags_WidthFixed, 34.0f);
                ImGui::TableSetupColumn("Nombre");
                ImGui::TableSetupColumn("Estado", ImGuiTableColumnFlags_WidthFixed, 98.0f);
                ImGui::TableSetupColumn("Rest", ImGuiTableColumnFlags_WidthFixed, 40.0f);
                ImGui::TableHeadersRow();
                for (const auto& p : procesos) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    char lbl[16];
                    std::snprintf(lbl, sizeof(lbl), "%d", p.PID);
                    if (ImGui::Selectable(lbl, st.pid_seleccionado == p.PID, ImGuiSelectableFlags_SpanAllColumns)) {
                        st.pid_seleccionado = p.PID;
                    }
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(p.nombre.c_str());
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(nombreEstado(p.estado));
                    ImGui::TableNextColumn();
                    ImGui::Text("%d", p.tiempo_restante);
                }
                ImGui::EndTable();
            }
            ImGui::EndChild();
        }
        ImGui::EndChild();

        // --- AREA PRINCIPAL DERECHA ---
        ImGui::SetCursorPos(ImVec2(rail_w, top_h));
        const float main_w = W - rail_w;

        ImGui::BeginChild("RightArea", ImVec2(main_w, body_h), false,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        {
            const float avail_y = ImGui::GetContentRegionAvail().y;
            const float sep_y = ImGui::GetStyle().ItemSpacing.y;
            const float altura_gantt = 86.0f;
            float altura_ram = std::clamp(avail_y * 0.36f, 235.0f, 250.0f);
            float altura_media = avail_y - altura_ram - altura_gantt - sep_y * 2.0f;
            if (altura_media < 140.0f) {
                altura_media = 140.0f;
                altura_ram = std::max(180.0f, avail_y - altura_media - altura_gantt - sep_y * 2.0f);
            }

            // 1) PHYSICAL RAM // 8 MARCOS DE 8 KB
            ImGui::BeginChild("RamPanel", ImVec2(main_w, altura_ram), true,
                              ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            {
                ImGui::PushFont(fuentes.bold);
                ImGui::Text("PHYSICAL RAM // 8 MARCOS DE 8 KB");
                ImGui::PopFont();
                if (!hist.eventos.empty()) {
                    const auto& ult = hist.eventos.back();
                    std::string resumen = textoEventoCorto(ult);
                    std::string callout = (ram.marcos_ocupados == 0 && hist.resumen.total_referencias > 0)
                                              ? ("RAM LIBERADA (0/8) // ÚLTIMO: " + resumen)
                                              : resumen;
                    const float txt_w = ImGui::CalcTextSize(callout.c_str()).x;
                    const float rx = std::max(320.0f, ImGui::GetWindowContentRegionMax().x - txt_w);
                    ImGui::SameLine(rx);
                    ImVec4 col_callout = (ram.marcos_ocupados == 0 && hist.resumen.total_referencias > 0)
                                             ? COL_SECUNDARIO
                                             : ImGui::ColorConvertU32ToFloat4(colorEvento(ult.tipo));
                    ImGui::TextColored(col_callout, "%s", callout.c_str());
                } else {
                    const char* sin_acc = "SIN ACCESOS AÚN";
                    const float txt_w = ImGui::CalcTextSize(sin_acc).x;
                    ImGui::SameLine(std::max(320.0f, ImGui::GetWindowContentRegionMax().x - txt_w));
                    ImGui::TextColored(COL_SECUNDARIO, "%s", sin_acc);
                }

                const int next_victim = tiene_tp_sel ? calcularNextVictimMarco(tp_sel, cfg.politica_memoria) : -1;
                const ImVec2 avail = ImGui::GetContentRegionAvail();
                const float gap = 8.0f;
                const float card_w = (avail.x - gap * 3.0f) / 4.0f;
                const float card_h = (avail.y - gap) / 2.0f;
                const ImVec2 base_pos = ImGui::GetCursorScreenPos();
                ImDrawList* dl = ImGui::GetWindowDrawList();

                for (int i = 0; i < TOTAL_MARCOS; ++i) {
                    const int col = i % 4;
                    const int row = i / 4;
                    ImVec2 p0(base_pos.x + col * (card_w + gap), base_pos.y + row * (card_h + gap));
                    ImVec2 p1(p0.x + card_w, p0.y + card_h);
                    const MarcoFisico& m = ram.marcos[i];

                    ImU32 bg = m.ocupado ? colorParaPid(m.pid).fondo : IM_COL32(226, 223, 215, 255);
                    ImU32 fg = m.ocupado ? colorParaPid(m.pid).texto : IM_COL32(110, 107, 99, 255);
                    dl->AddRectFilled(p0, p1, bg);
                    dl->AddRect(p0, p1, IM_COL32(20, 20, 20, 255), 0.0f, 0, 1.0f);

                    if (i == st.marco_destello && ahora < st.tiempo_destello_fin) {
                        dl->AddRect(p0, p1, st.color_destello, 0.0f, 0, 3.0f);
                    }

                    char num[8];
                    std::snprintf(num, sizeof(num), "%02d", i);
                    dl->AddText(fuentes.frame_num, 30.0f, ImVec2(p0.x + 10.0f, p0.y + 6.0f), fg, num);

                    if (i == next_victim) {
                        dl->AddRectFilled(ImVec2(p1.x - 86.0f, p0.y + 6.0f), ImVec2(p1.x - 6.0f, p0.y + 22.0f),
                                          IM_COL32(20, 20, 20, 255));
                        dl->AddText(ImVec2(p1.x - 82.0f, p0.y + 7.0f), IM_COL32(255, 255, 255, 255), "NEXT VICTIM");
                    }

                    if (m.ocupado) {
                        char l1[48];
                        std::snprintf(l1, sizeof(l1), "PID %d // PAG %d", m.pid, m.pagina_logica);
                        dl->AddText(fuentes.bold, 15.0f, ImVec2(p0.x + 10.0f, p1.y - 38.0f), fg, l1);
                    } else {
                        dl->AddText(fuentes.bold, 15.0f, ImVec2(p0.x + 10.0f, p1.y - 38.0f), fg, "[FREE]");
                        dl->AddText(ImVec2(p0.x + 10.0f, p1.y - 20.0f), fg, "VACÍO // 8 KB");
                    }
                }
            }
            ImGui::EndChild();

            // 2) ZONA MEDIA 50% / 50%
            const float half_w = main_w * 0.5f;
            ImGui::BeginChild("PageTablePanel", ImVec2(half_w, altura_media), true,
                              ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            {
                if (tiene_tp_sel) {
                    ImGui::PushFont(fuentes.bold);
                    ImGui::Text("TABLA DE PÁGINAS // PID %d (%s)", tp_sel.pid, tp_sel.nombre_proceso.c_str());
                    ImGui::PopFont();
                    ImGui::TextColored(COL_SECUNDARIO, "CONJUNTO RESIDENTE: %d / %d MARCOS MAX",
                                       tp_sel.marcos_asignados, MAX_MARCOS_POR_PROCESO);

                    // Secuencia de referencias con indicador del tick en curso
                    int idx_actual = -1;
                    for (const auto& p : procesos) {
                        if (p.PID == tp_sel.pid) {
                            if (p.estado != EstadoProceso::TERMINATED) {
                                idx_actual = p.tiempo_rafaga - p.tiempo_restante;
                            }
                            break;
                        }
                    }
                    std::string seq_txt = "SECUENCIA (" + std::to_string(tp_sel.secuencia_referencias.size()) + " ticks): [";
                    for (std::size_t i = 0; i < tp_sel.secuencia_referencias.size(); ++i) {
                        if (i > 0) seq_txt += ", ";
                        if (static_cast<int>(i) == idx_actual) {
                            seq_txt += ">" + std::to_string(tp_sel.secuencia_referencias[i]) + "<";
                        } else {
                            seq_txt += std::to_string(tp_sel.secuencia_referencias[i]);
                        }
                    }
                    seq_txt += "]";
                    ImGui::TextWrapped("%s", seq_txt.c_str());

                    if (ImGui::BeginTable("TblPag", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) {
                        ImGui::TableSetupColumn("PÁG");
                        ImGui::TableSetupColumn("MARCO");
                        ImGui::TableSetupColumn("P");
                        ImGui::TableSetupColumn("CARGA");
                        ImGui::TableSetupColumn("ÚLT. USO");
                        ImGui::TableHeadersRow();
                        for (const auto& e : tp_sel.entradas) {
                            ImGui::TableNextRow();
                            ImGui::TableNextColumn(); ImGui::Text("%d", e.pagina_logica);
                            ImGui::TableNextColumn();
                            if (e.presente) ImGui::Text("%02d", e.marco_fisico);
                            else ImGui::Text("-");
                            ImGui::TableNextColumn(); ImGui::Text("%d", e.presente ? 1 : 0);
                            ImGui::TableNextColumn();
                            if (e.tick_carga < 0) ImGui::Text("-");
                            else ImGui::Text("%d", e.tick_carga);
                            ImGui::TableNextColumn();
                            if (e.tick_ultimo_uso < 0) ImGui::Text("-");
                            else ImGui::Text("%d", e.tick_ultimo_uso);
                        }
                        ImGui::EndTable();
                    }
                } else {
                    ImGui::PushFont(fuentes.bold);
                    ImGui::Text("TABLA DE PÁGINAS");
                    ImGui::PopFont();
                    ImGui::TextColored(COL_SECUNDARIO, "Crea o carga un proceso para inspeccionar su tabla de páginas.");
                }
            }
            ImGui::EndChild();

            ImGui::SameLine(0, 0);
            ImGui::BeginChild("EventLogPanel", ImVec2(main_w - half_w, altura_media), true,
                              ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            {
                ImGui::PushFont(fuentes.bold);
                ImGui::Text("EVENT LOG // HISTORIAL DE MEMORIA");
                ImGui::PopFont();
                ImGui::Text("REF: %d | HITS: %d (%.1f%%) | FAULTS: %d (%.1f%%) | REEMPL: %d",
                            hist.resumen.total_referencias,
                            hist.resumen.total_hits, hist.resumen.porcentaje_hits(),
                            hist.resumen.total_faults, hist.resumen.porcentaje_faults(),
                            hist.resumen.total_reemplazos);

                ImGui::BeginChild("EventList", ImVec2(-1, -1), false);
                for (auto it = hist.eventos.rbegin(); it != hist.eventos.rend(); ++it) {
                    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colorEvento(it->tipo)),
                                       "[T%02d] %s", it->tick, textoEventoCorto(*it).c_str());
                }
                ImGui::Dummy(ImVec2(0.0f, 10.0f));
                ImGui::EndChild();
            }
            ImGui::EndChild();

            // 3) GANTT
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 6.0f));
            ImGui::BeginChild("GanttPanel", ImVec2(main_w, altura_gantt), true, ImGuiWindowFlags_HorizontalScrollbar);
            {
                ImGui::PushFont(fuentes.bold);
                ImGui::Text("DIAGRAMA DE GANTT // CPU ALLOCATION TIMELINE");
                ImGui::PopFont();
                ImDrawList* dl = ImGui::GetWindowDrawList();
                const ImVec2 p0 = ImGui::GetCursorScreenPos();
                const float px_por_tick = 32.0f;
                float max_x = 0.0f;
                int max_tick = 0;
                for (const auto& seg : gantt) {
                    float x0 = p0.x + seg.inicio * px_por_tick;
                    float x1 = p0.x + seg.fin * px_por_tick;
                    max_x = std::max(max_x, x1 - p0.x);
                    max_tick = std::max(max_tick, seg.fin);
                    ImU32 bg = (seg.pid == 0) ? IM_COL32(226, 223, 215, 255) : colorParaPid(seg.pid).fondo;
                    ImU32 fg = (seg.pid == 0) ? IM_COL32(20, 20, 20, 255) : colorParaPid(seg.pid).texto;
                    dl->AddRectFilled(ImVec2(x0, p0.y), ImVec2(x1, p0.y + 24.0f), bg);
                    dl->AddRect(ImVec2(x0, p0.y), ImVec2(x1, p0.y + 24.0f), IM_COL32(20, 20, 20, 255));
                    dl->AddText(ImVec2(x0 + 4.0f, p0.y + 4.0f), fg, seg.nombre.c_str());
                }
                // Regla inferior de ticks (00, 02, 04...)
                const float rule_y = p0.y + 26.0f;
                for (int t = 0; t <= max_tick; t += 2) {
                    float tx = p0.x + t * px_por_tick;
                    char tbuf[16];
                    std::snprintf(tbuf, sizeof(tbuf), "%02d", t);
                    dl->AddText(ImVec2(tx, rule_y), IM_COL32(92, 90, 84, 255), tbuf);
                }
                ImGui::Dummy(ImVec2(std::max(max_x + 20.0f, 100.0f), 40.0f));
                if (reloj != st.ultimo_reloj_gantt) {
                    st.ultimo_reloj_gantt = reloj;
                    ImGui::SetScrollHereX(1.0f);
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleVar();
        }
        ImGui::EndChild();

        ImGui::End();

        ImGui::Render();
        int dw = 0, dh = 0;
        glfwGetFramebufferSize(win, &dw, &dh);
        glViewport(0, 0, dw, dh);
        glClearColor(COL_PAPEL.x, COL_PAPEL.y, COL_PAPEL.z, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        // Captura opcional del framebuffer antes de hacer swap
        bool hacer_captura = false;
        std::string ruta_captura;
        {
            Cerrojo c(mutex_);
            if (captura_pendiente_) {
                if (captura_frames_restantes_ > 1) {
                    --captura_frames_restantes_;
                } else {
                    hacer_captura = true;
                    ruta_captura = captura_ruta_;
                }
            }
        }
        if (hacer_captura) {
            bool ok = false;
            if (dw > 0 && dh > 0) {
                std::vector<unsigned char> pixels(static_cast<std::size_t>(dw) * dh * 3);
                glReadBuffer(GL_BACK);
                glPixelStorei(GL_PACK_ALIGNMENT, 1);
                glReadPixels(0, 0, dw, dh, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
                std::ofstream out(ruta_captura, std::ios::binary);
                if (out) {
                    out << "P6\n" << dw << " " << dh << "\n255\n";
                    const std::size_t stride = static_cast<std::size_t>(dw) * 3;
                    for (int y = dh - 1; y >= 0; --y) {
                        out.write(reinterpret_cast<const char*>(pixels.data() + static_cast<std::size_t>(y) * stride),
                                  static_cast<std::streamsize>(stride));
                    }
                    ok = out.good();
                }
            }
            Cerrojo c(mutex_);
            captura_pendiente_ = false;
            captura_exito_ = ok;
            pthread_cond_broadcast(&cond_captura_);
        }

        glfwSwapBuffers(win);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(win);
    glfwTerminate();

    Cerrojo c(mutex_);
    abierta_ = false;
    captura_pendiente_ = false;
    captura_exito_ = false;
    pthread_cond_broadcast(&cond_captura_);
}

#else

InterfazGrafica::InterfazGrafica(ContextoCli& ctx)
    : ctx_(ctx), hilo_(), hilo_creado_(false), abierta_(false), cierre_solicitado_(false) {
    (void)ctx_;
    pthread_mutex_init(&mutex_, nullptr);
}

InterfazGrafica::~InterfazGrafica() {
    pthread_mutex_destroy(&mutex_);
}

bool InterfazGrafica::abrir() { return false; }
void InterfazGrafica::solicitar_cierre() {}
void InterfazGrafica::detener_y_unir() {}
bool InterfazGrafica::esta_abierta() const { return false; }
void* InterfazGrafica::punto_entrada(void*) { return nullptr; }
void InterfazGrafica::bucle_gui() {}

#endif
