"""
Simulador de las dos estaciones IoT (4 sensores + estado).

Publica por MQTT datos falsos con el mismo formato que mandarán el ESP32 y el
Arduino UNO Q, para probar el servidor (Mosquitto -> Telegraf -> InfluxDB -> Grafana)
sin tener los circuitos. Recorre los 6 escenarios uno tras otro.

  ESP32   (esp32-01): distancia (cm), tactil (0/1)
  UNO Q   (unoq-01) : luz (ADC), sonido (ADC), estado (1-6, calculado con clasificador.py)

Instalar:  pip install paho-mqtt
Usar:      python simulador.py                          (servidor en esta misma compu)
           python simulador.py --host 192.168.1.50 --intervalo 1
           python simulador.py --escenario 5            (quedarse fijo en un escenario)
"""
import argparse
import json
import random
import time

import paho.mqtt.client as mqtt

from clasificador import Clasificador, NOMBRES

# Rangos de cada sensor por escenario: (distancia, tactil, luz, sonido)
ESCENARIOS = {
    1: ((90, 200), 0, (600, 900), (20, 80)),     # todo despejado
    2: ((25, 45), 1, (600, 900), (20, 80)),      # visita tocando el timbre (día)
    3: ((30, 45), 0, (50, 200), (20, 80)),       # merodeo nocturno
    4: ((15, 35), 0, (400, 800), (300, 700)),    # golpes en la puerta
    5: ((5, 25), 1, (50, 200), (300, 700)),      # intrusión / crítica
    6: ((90, 200), 0, (50, 200), (300, 700)),    # actividad solo interior
}

# Formato acordado: tópico iot/<estacion>/<sensor>, payload JSON con estos campos.
SENSORES = [
    ("esp32-01", "distancia", "cm"),
    ("esp32-01", "tactil", "bool"),
    ("unoq-01", "luz", "adc"),
    ("unoq-01", "sonido", "adc"),
]


def generar(escenario: int) -> dict:
    dist, tactil, luz, sonido = ESCENARIOS[escenario]
    return {
        "distancia": round(random.uniform(*dist), 1),
        "tactil": tactil,
        "luz": round(random.uniform(*luz)),
        "sonido": round(random.uniform(*sonido)),
    }


def publicar(cliente, estacion, sensor, valor, unidad):
    datos = {"estacion": estacion, "sensor": sensor, "valor": valor, "unidad": unidad}
    cliente.publish(f"iot/{estacion}/{sensor}", json.dumps(datos))


def main() -> None:
    parser = argparse.ArgumentParser(description="Simulador de estaciones IoT")
    parser.add_argument("--host", default="localhost", help="IP del servidor MQTT")
    parser.add_argument("--puerto", type=int, default=1883)
    parser.add_argument("--intervalo", type=float, default=1, help="segundos entre envíos")
    parser.add_argument("--duracion", type=float, default=20, help="segundos en cada escenario")
    parser.add_argument("--escenario", type=int, choices=range(1, 7), help="fijar un escenario")
    args = parser.parse_args()

    cliente = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="simulador")
    cliente.connect(args.host, args.puerto)
    cliente.loop_start()
    print(f"Conectado a {args.host}:{args.puerto}. Ctrl+C para detener.")

    clasificador = Clasificador()
    inicio = time.time()
    try:
        while True:
            if args.escenario:
                escenario = args.escenario
            else:
                escenario = int((time.time() - inicio) // args.duracion) % 6 + 1

            lecturas = generar(escenario)
            for estacion, sensor, unidad in SENSORES:
                valor = lecturas[sensor]
                clasificador.actualizar(sensor, valor)
                publicar(cliente, estacion, sensor, valor, unidad)

            estado = clasificador.estado()
            publicar(cliente, "unoq-01", "estado", estado, "escenario")
            print(f"[simulando {escenario}] {lecturas} -> estado {estado}: {NOMBRES[estado]}")
            time.sleep(args.intervalo)
    except KeyboardInterrupt:
        print("\nSimulador detenido.")
    finally:
        cliente.loop_stop()
        cliente.disconnect()


if __name__ == "__main__":
    main()
