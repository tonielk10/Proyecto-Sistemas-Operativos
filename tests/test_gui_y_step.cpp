// Pruebas unitarias para el modo STEP en EstadoSimulador/Motor y el comando gui.
#include "../include/Comandos.h"
#include "../include/Mensajes.h"
#include "../include/Motor.h"
#include "../include/RegistroGantt.h"

#include <iostream>
#include <sstream>
#include <string>
#include <unistd.h>
#include <vector>

#define CHECK(cond) do { if (!(cond)) { \
    std::cerr << "FALLO linea " << __LINE__ << ": " #cond "\n"; return 1; } } while (0)

namespace {

struct Entorno {
    EstadoSimulador estado;
    TablaProcesos tabla;
    ColaListos cola;
    ListaLlegadas llegadas;
    GestorMemoria memoria{42};
    GestorProcesos gestor{estado, tabla, cola, llegadas, memoria};
    RegistroGantt gantt;
    ContextoCli ctx{estado, tabla, cola, llegadas, gestor, memoria, false};
    Entorno() { ctx.gantt = &gantt; }
};

std::string capturar(ManejadorComando f, Entorno& e, const std::vector<std::string>& args) {
    std::ostringstream buf;
    std::streambuf* viejo = std::cout.rdbuf(buf.rdbuf());
    f(args, e.ctx);
    std::cout.rdbuf(viejo);
    return buf.str();
}

} // namespace

int main() {
    // 1. STEP sin procesos pendientes: no avanza el reloj y sigue pausado.
    {
        Entorno e;
        Motor motor(e.estado, e.tabla, e.cola, e.llegadas, e.gestor, e.gantt, e.memoria);
        motor.iniciar_hilo();

        e.estado.solicitar_paso();
        usleep(40000);
        CHECK(e.estado.leer_reloj() == 0);
        CHECK(e.estado.esta_pausado());

        motor.detener_y_unir();
    }

    // 2. STEP con proceso activo: avanza exactamente 1 tick y vuelve a pausa.
    {
        Entorno e;
        e.estado.set_velocidad(500);
        int pid = e.gestor.crear_proceso("P_Step", 3, 2, 16);
        CHECK(pid > 0);

        Motor motor(e.estado, e.tabla, e.cola, e.llegadas, e.gestor, e.gantt, e.memoria);
        motor.iniciar_hilo();

        e.estado.solicitar_paso();
        for (int i = 0; i < 50 && e.estado.leer_reloj() < 1; ++i) usleep(10000);

        CHECK(e.estado.leer_reloj() == 1);
        CHECK(e.estado.esta_pausado());

        PCB p(0, "", 0, 0, 0);
        CHECK(e.tabla.obtener(pid, p));
        CHECK(p.tiempo_restante == 2);

        motor.detener_y_unir();
    }

    // 3. Comando gui: rechaza argumentos extra y reporta estado sin GUI=1.
    {
        Entorno e;
        std::string err = capturar(comandoGui, e, {"extra"});
        CHECK(err.find("[ERROR DE SINTAXIS]") != std::string::npos);
        CHECK(err.find(Mensajes::USO_GUI) != std::string::npos);

#ifndef HABILITAR_GUI
        std::string info = capturar(comandoGui, e, {});
        CHECK(info.find("[INFO] Interfaz grafica no habilitada") != std::string::npos);
#endif
    }

    return 0;
}
