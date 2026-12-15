#include "../include/Comandos.h"
#include "../include/ConstantesMemoria.h"
#include "../include/Mensajes.h"
#include "../include/ValidadorNombre.h"
#include "../include/ParserEntero.h"
#include <iostream>

void comandoCreate(const std::vector<std::string>& args, ContextoCli& ctx) {
    // 1. Validar la cantidad de argumentos (nombre, burst y tam_kb obligatorios, prioridad opcional)
    if (args.size() != 3 && args.size() != 4) {
        std::cout << Mensajes::errorSintaxis("Parametros insuficientes o excedidos para create.", Mensajes::USO_CREATE) << "\n";
        return;
    }

    std::string nombre = args[0];

    // 2. Validar el nombre del proceso usando el módulo ValidadorNombre
    if (!nombreValido(nombre)) {
        std::cout << Mensajes::errorTipo("El nombre del proceso no es valido.") << "\n";
        return;
    }

    // 3. Validar y parsear el Burst Time
    long burst_long = 0;
    ResultadoParseo res_burst = parsearEntero(args[1], 1, 1000000, burst_long);
    if (res_burst != ResultadoParseo::OK) {
        std::cout << Mensajes::errorTipo("El burst debe ser un numero entero positivo valido.") << "\n";
        return;
    }
    int burst_time = static_cast<int>(burst_long);

    // 4. Validar y parsear el tamaño en KB (tam_kb)
    long tam_long = 0;
    ResultadoParseo res_tam = parsearEntero(args[2], TAM_KB_MIN, TAM_KB_MAX, tam_long);
    if (res_tam == ResultadoParseo::NO_ENTERO) {
        std::cout << Mensajes::errorTipo("El tamano en KB debe ser un numero entero valido.") << "\n";
        return;
    }
    if (res_tam == ResultadoParseo::FUERA_DE_RANGO) {
        std::cout << Mensajes::errorParametro("El tamano en KB debe estar entre " +
                                              std::to_string(TAM_KB_MIN) + " y " +
                                              std::to_string(TAM_KB_MAX) + ".") << "\n";
        return;
    }
    int tam_kb = static_cast<int>(tam_long);

    // 5. Validar y parsear la Prioridad (opcional, por defecto 3, rango de 1 a 5)
    int prioridad = 3;
    if (args.size() == 4) {
        long prio_long = 0;
        ResultadoParseo res_prio = parsearEntero(args[3], 1, 5, prio_long);
        if (res_prio != ResultadoParseo::OK) {
            std::cout << Mensajes::errorParametro("La prioridad debe ser un entero entre 1 y 5.") << "\n";
            return;
        }
        prioridad = static_cast<int>(prio_long);
    }

    // 6. Crear el proceso a través del GestorProcesos usando el contexto
    int nuevo_pid = ctx.gestor.crear_proceso(nombre, burst_time, prioridad, tam_kb);

    if (nuevo_pid > 0) {
        std::cout << Mensajes::mensajeOk("Proceso '" + nombre + "' creado exitosamente con PID " + std::to_string(nuevo_pid)) << "\n";
    } else {
        std::cout << Mensajes::errorGeneral("No se pudo crear el proceso en el sistema.") << "\n";
    }
}