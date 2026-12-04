"""
Lógica de escenarios del sistema (inteligencia cruzada de los 4 sensores).

Este mismo archivo lo usa:
  - el simulador (para probar el dashboard sin circuitos), y
  - el Python del Arduino UNO Q (App Lab), que es quien decide el estado real.

Entradas (lo que publican las estaciones):
  ESP32   -> distancia (cm), tactil (0/1)
  UNO Q   -> luz (lectura ADC 0-1023 de la LDR), sonido (amplitud pico a pico 0-1023)

Salida: un número de 1 a 6 que se publica en  iot/unoq-01/estado
  1 Sistema seguro            🟢
  2 Visita en puerta          🔵
  3 Merodeo nocturno          🟡
  4 Golpes en la puerta       🟠
  5 ALERTA CRÍTICA            🔴
  6 Actividad solo interior   🟣
"""
import time

# --- Umbrales (ajústalos al calibrar con los circuitos reales) ---
UMBRAL_NOCHE = 300          # luz por debajo de esto = Modo Noche (depende de cómo armen el divisor de la LDR)
UMBRAL_RUIDO = 200          # amplitud de sonido por encima de esto = sonido/vibración ALTO
DIST_CRITICA = 30           # cm
DIST_GOLPE = 40             # cm
DIST_CERCA = 50             # cm
SEGUNDOS_MERODEO = 4        # tiempo cerca de la puerta sin tocar para considerarlo merodeo

NOMBRES = {
    1: "Sistema seguro",
    2: "Visita en puerta",
    3: "Merodeo nocturno",
    4: "Golpes en la puerta",
    5: "ALERTA CRÍTICA",
    6: "Actividad solo interior",
}


class Clasificador:
    """Guarda la última lectura de cada sensor y calcula el escenario."""

    def __init__(self):
        self.distancia = 400.0   # sin dato = lejos
        self.tactil = 0
        self.luz = 1023
        self.sonido = 0
        self._cerca_desde = None  # momento en que alguien quedó a < DIST_CERCA sin tocar

    def actualizar(self, sensor: str, valor: float) -> None:
        if sensor in ("distancia", "tactil", "luz", "sonido"):
            setattr(self, sensor, valor)

    def estado(self, ahora: float | None = None) -> int:
        ahora = time.time() if ahora is None else ahora
        noche = self.luz < UMBRAL_NOCHE
        ruido = self.sonido > UMBRAL_RUIDO
        tocado = self.tactil >= 1
        d = self.distancia

        # Temporizador de merodeo: alguien cerca sin tocar
        if d < DIST_CERCA and not tocado:
            if self._cerca_desde is None:
                self._cerca_desde = ahora
        else:
            self._cerca_desde = None
        merodeando = (self._cerca_desde is not None
                      and ahora - self._cerca_desde >= SEGUNDOS_MERODEO)

        # Orden = prioridad (el más grave primero)
        if d < DIST_CRITICA and tocado and noche and ruido:
            return 5
        if d < DIST_GOLPE and ruido:
            return 4
        if d < DIST_CERCA and tocado:
            return 2
        if merodeando and noche:
            return 3
        if ruido and d >= DIST_GOLPE:
            return 6
        return 1
