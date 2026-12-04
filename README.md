# Servidor del Proyecto IoT

```
ESP32 / Arduino UNO Q  --MQTT-->  Mosquitto  -->  Telegraf  -->  InfluxDB  -->  Grafana
     (estaciones)                 (broker)       (puente)      (base NoSQL)   (dashboard)
```

## Formato de datos (contrato entre estaciones y servidor)

- **Tópico:** `iot/<estacion>/<sensor>` — por ejemplo `iot/esp32-01/luz`
- **Payload (JSON):**
  ```json
  {"estacion": "esp32-01", "sensor": "luz", "valor": 742.5, "unidad": "lux"}
  ```
- `valor` siempre es numérico. La hora la pone el servidor al recibir el mensaje.
- Nombres de estación usados en el dashboard: `esp32-01` y `unoq-01`.

### Sensores del sistema

| Estación | Tópico | Sensor | Valor |
|---|---|---|---|
| ESP32 (exterior / puerta) | `iot/esp32-01/distancia` | Ultrasónico HC-SR04 | cm |
| ESP32 | `iot/esp32-01/tactil` | Táctil TTP223 | 0 / 1 |
| Arduino UNO Q (interior) | `iot/unoq-01/luz` | Fotorresistencia LDR | ADC 0-1023 |
| Arduino UNO Q | `iot/unoq-01/sonido` | KY-037 (o SW-420) | amplitud pico a pico 0-1023 (o 0/1) |
| Arduino UNO Q | `iot/unoq-01/estado` | Calculado (no es sensor) | escenario 1-6 |

### Escenarios (`estado`)

El UNO Q escucha por MQTT los datos del ESP32, los cruza con su luz y sonido usando
`simulador/clasificador.py` y publica el resultado en `iot/unoq-01/estado`.
Los umbrales están al inicio de ese archivo para calibrarlos con los circuitos reales.

| Valor | Escenario |
|---|---|
| 1 | 🟢 Sistema seguro |
| 2 | 🔵 Visita en puerta (cerca + toca) |
| 3 | 🟡 Merodeo nocturno (cerca > 4 s sin tocar, de noche) |
| 4 | 🟠 Golpes en la puerta (cerca + ruido alto) |
| 5 | 🔴 ALERTA CRÍTICA (muy cerca + toca + noche + ruido alto) |
| 6 | 🟣 Actividad solo interior (ruido alto sin nadie en la puerta) |

## Cómo levantarlo (Windows)

1. Instala y abre **Docker Desktop**.
2. En esta carpeta, en PowerShell:
   ```powershell
   docker compose up -d
   docker compose ps        # los 4 contenedores deben decir "running"
   ```
3. Prueba con el simulador (necesitas Python):
   ```powershell
   pip install paho-mqtt
   python simulador\simulador.py
   ```
   El simulador recorre los 6 escenarios (20 s cada uno). Para fijar uno:
   `python simulador\simulador.py --escenario 5`
4. Abre **http://localhost:3000** (usuario y contraseña en `.env`) →
   Dashboards → *Proyecto IoT* → *Proyecto IoT · Estaciones*. En unos segundos aparecen los datos.

InfluxDB también tiene su interfaz en **http://localhost:8086** para ver los datos crudos.

## Conectar las placas reales

- Las placas deben estar en **la misma red Wi-Fi** que la compu con Docker.
- Usa la IP de la compu como servidor MQTT (sácala con `ipconfig`, la "Dirección IPv4"), puerto `1883`.
- Si no llegan datos, permite el puerto 1883 en el Firewall de Windows (la primera vez suele preguntar).
- Para ver los mensajes en vivo y saber si están llegando:
  ```powershell
  docker exec -it mosquitto mosquitto_sub -t "iot/#" -v
  ```

## Comandos útiles

| Acción | Comando |
|---|---|
| Ver logs de Telegraf (errores al guardar) | `docker compose logs -f telegraf` |
| Apagar todo | `docker compose down` |
| Apagar y **borrar los datos** | `docker compose down -v` |
