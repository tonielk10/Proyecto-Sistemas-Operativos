// Punto de entrada del simulador: crea las estructuras compartidas, las agrupa
// en el ContextoCli y arranca la consola.
// El motor corre en su propio hilo; el CLI corre en el hilo principal.

#include "../include/Cli.h"
#include "../include/ContextoCli.h"
#include "../include/EstadoSimulador.h"
#include "../include/TablaProcesos.h"
#include "../include/ColaListos.h"
#include "../include/ListaLlegadas.h"
#include "../include/GestorMemoria.h"
#include "../include/GestorProcesos.h"
#include "../include/Motor.h"
#include "../include/RegistroGantt.h"
#include "../include/InterfazGrafica.h"

int main() {
    EstadoSimulador estado;
    TablaProcesos tabla;
    ColaListos cola;
    ListaLlegadas llegadas;
    GestorMemoria memoria;
    GestorProcesos gestor(estado, tabla, cola, llegadas, memoria);
    RegistroGantt gantt;
    Motor motor(estado, tabla, cola, llegadas, gestor, gantt, memoria);
    ContextoCli ctx{estado, tabla, cola, llegadas, gestor, memoria};
    ctx.gantt = &gantt;
    InterfazGrafica gui(ctx);
    ctx.gui = &gui;

    motor.iniciar_hilo();
    Cli cli(ctx);
    cli.ejecutar();
    gui.detener_y_unir();
    motor.detener_y_unir();
    return 0;
}
