<p align="center">
<a href="../README.md">English</a> ·
<b>Español</b> ·
<a href="README_IT.md">Italiano</a> ·
<a href="README_FR.md">Français</a> ·
<a href="README_PT.md">Português</a> ·
<a href="README_JA.md">日本語</a> ·
<a href="README_ZH.md">中文</a>
</p>

# rtl_tcp_plus

Un servidor de transmisión para el RTL-SDR (incluido el RTL-SDR Blog V4 en HF) que envía una **rebanada angosta
y ya filtrada** de la banda en lugar de todo el IQ crudo, como hace SpyServer. La meta es un receptor remoto que
se mantenga fluido por Wi-Fi y llegue a todas las bandas que el dongle alcanza, para
[DX Pocket](../../DXPocket) y cualquier otro cliente de SpyServer.

Licencia: BSD de 3 cláusulas (ver `LICENSE`). Escrito desde cero; no usa código de otros proyectos.

## Contenido

**[Parte 1 · Instalar en Linux](#p1)**
1. [Qué necesitas](#p1-1)
2. [Instalar el driver RTL-SDR Blog y `rtl_tcp`](#p1-2)
3. [Compilar e instalar `rtl_tcp_plus`](#p1-3)
4. [Ejecutarlo](#p1-4)
5. [Mantenerlo funcionando](#p1-5)
6. [Conectar DX Pocket](#p1-6)
7. [Red y seguridad](#p1-7)
8. [Solución de problemas](#p1-8)

**[Parte 2 · Técnica](#p2)**
1. [Por qué](#p2-1)
2. [Diseño](#p2-2)
3. [Camino de la señal](#p2-3)
4. [Ventana y resintonía](#p2-4)
5. [Protocolos](#p2-5)
6. [Opciones](#p2-6)
7. [Estado](#p2-7)
8. [Mediciones](#p2-8)
9. [Compilar y probar](#p2-9)

---

<a id="p1"></a>
# Parte 1 · Instalar en Linux

Los pasos son para Debian, Ubuntu y Raspberry Pi OS (`apt`); también van los nombres de paquetes de Fedora y
Arch. El servidor se probó con un RTL-SDR Blog V4 real desde otra máquina de la red local (ver
[Estado](#p2-7)). Los comandos de Linux de esta parte siguen las instrucciones de los drivers y del `Makefile`
del proyecto; no se volvieron a ejecutar todos para esta guía, así que avisa si alguno falla.

<a id="p1-1"></a>
## 1.1 Qué necesitas

- Una computadora o placa con Linux (una ARM64 como la Raspberry Pi debería servir; su uso de CPU **no se ha
  medido**), en la misma red que tu teléfono.
- Un dongle RTL-SDR. Para HF (por debajo de 28.8 MHz) en el **RTL-SDR Blog V4** necesitas la versión Blog del driver.
- Un compilador de C, `make`, `git`, `cmake` y las cabeceras de `libusb`.

```
# Debian, Ubuntu, Raspberry Pi OS
sudo apt update
sudo apt install build-essential git cmake pkg-config libusb-1.0-0-dev

# Fedora
sudo dnf install gcc make git cmake pkgconf-pkg-config libusb1-devel

# Arch
sudo pacman -S base-devel git cmake libusb
```

<a id="p1-2"></a>
## 1.2 Instalar el driver RTL-SDR Blog y `rtl_tcp`

`rtl_tcp_plus` no habla con el dongle USB: lee un `rtl_tcp` local, que lleva la `librtlsdr` GPL. Usa el fork
**RTL-SDR Blog**, para que funcione el convertidor del V4 (HF).

Si instalaste `rtl-sdr` desde tu distribución, quítalo antes, para que no tape la versión Blog:

```
sudo apt purge ^librtlsdr
sudo apt remove rtl-sdr
```

Después compila e instala el driver Blog:

```
git clone https://github.com/rtlsdrblog/rtl-sdr-blog
cd rtl-sdr-blog
mkdir build && cd build
cmake ../ -DINSTALL_UDEV_RULES=ON
make
sudo make install
sudo cp ../rtl-sdr.rules /etc/udev/rules.d/
sudo ldconfig
```

Evita que el kernel tome el dongle como televisión; luego desconéctalo y vuelve a conectarlo (o reinicia):

```
echo 'blacklist dvb_usb_rtl28xxu' | sudo tee /etc/modprobe.d/blacklist-dvb_usb_rtl28xxu.conf
```

Comprueba que el dongle funciona:

```
rtl_test -t
```

<a id="p1-3"></a>
## 1.3 Compilar e instalar `rtl_tcp_plus`

```
git clone https://github.com/neam7/rtl_tcp_plus.git
cd rtl_tcp_plus
make                  # build/rtl_tcp_plus
make test             # pruebas unitarias del filtro y del sintonizador
sudo make install     # /usr/local/bin/rtl_tcp_plus   (PREFIX=... para cambiarlo)
```

Solo necesita un compilador de C, `libm` y pthreads.

<a id="p1-4"></a>
## 1.4 Ejecutarlo

Dos programas, en dos terminales (o deja que [el supervisor](#p1-5) lo haga):

```
rtl_tcp -a 127.0.0.1 -p 1234      # el dongle; solo se alcanza desde esta máquina
rtl_tcp_plus -p 5555              # aquí se conectan los clientes SpyServer
```

`rtl_tcp_plus -h` lista las opciones ([Opciones](#p2-6)). El dongle solo se abre mientras un cliente recibe.
Atiende a **un cliente a la vez**; un segundo espera a que salga el primero.

<a id="p1-5"></a>
## 1.5 Mantenerlo funcionando

`contrib/rtl-tcp-monitor.sh` arranca `rtl_tcp` (solo local) y `rtl_tcp_plus` juntos y vuelve a arrancar ambos
a los 10 s si alguno se cae. Cópialo, edita las rutas del inicio (`RTL_TCP`, `RTL_TCP_PLUS` y **`LOG`**, que
apunta a la carpeta personal del autor) y hazlo ejecutable:

```
sudo install -m 755 contrib/rtl-tcp-monitor.sh /usr/local/bin/rtl-tcp-monitor.sh
```

Para arrancarlo con el sistema, una unidad de `systemd` (un ejemplo, no probado aquí), guardada como
`/etc/systemd/system/rtl-tcp-plus.service`:

```
[Unit]
Description=rtl_tcp y rtl_tcp_plus para DX Pocket
After=network-online.target
Wants=network-online.target

[Service]
ExecStart=/usr/local/bin/rtl-tcp-monitor.sh
Restart=always

[Install]
WantedBy=multi-user.target
```

```
sudo systemctl daemon-reload
sudo systemctl enable --now rtl-tcp-plus
```

El script necesita `bash` 4.3 o más nuevo (`wait -n`).

<a id="p1-6"></a>
## 1.6 Conectar DX Pocket

En DX Pocket abre **Remote SDR**, elige la tecla **Airspy** (SpyServer) y escribe la dirección de la computadora,
por ejemplo `spy://192.168.1.50:5555` o `192.168.1.50:5555`. No uses la tecla RTL-SDR (`rtl://`): esa es para
un `rtl_tcp` simple, sin este servidor.

<a id="p1-7"></a>
## 1.7 Red y seguridad

- `rtl_tcp_plus` escucha en **todas** las interfaces de la computadora y **no tiene contraseña ni cifrado**.
  Úsalo en tu red de casa, o por una VPN como WireGuard. **No abras el puerto 5555 en tu router.**
- `rtl_tcp` debe quedarse en `127.0.0.1`, para que el flujo crudo no quede expuesto.
- Si usas un firewall, abre el puerto solo a tu red, por ejemplo con `ufw`:

```
sudo ufw allow from 192.168.1.0/24 to any port 5555 proto tcp
```

<a id="p1-8"></a>
## 1.8 Solución de problemas

| Síntoma | Qué revisar |
|---|---|
| `rtl_test` dice `usb_claim_interface error -6` o no encuentra el dispositivo | El driver del kernel tiene el dongle: haz el `blacklist` del paso 1.2, desconecta y conecta el dongle, o reinicia. |
| Solo funciona como root | Faltan las reglas udev: copia `rtl-sdr.rules` a `/etc/udev/rules.d/` y conecta de nuevo el dongle. |
| No hay HF en un V4 | Estás usando el `rtl_tcp` de tu distribución, no el de Blog. Revisa con `which rtl_tcp` y reinstala como en 1.2. |
| DX Pocket no conecta | ¿Está corriendo? `ss -ltnp \| grep -E '1234\|5555'` debe mostrar los dos puertos. ¿Misma red? ¿Firewall? |
| El sonido se entrecorta o la cascada va lenta | Deja el `-r 1024000` por defecto. Con Wi-Fi débil, acerca la computadora o usa cable. |
| Un segundo teléfono no conecta | Es un cliente a la vez: espera a que salga el primero. |

---

<a id="p2"></a>
# Parte 2 · Técnica

<a id="p2-1"></a>
## 2.1 Por qué

`rtl_tcp` envía cada muestra que produce el dongle: 3.8 Mbit/s a 240 kHz y 15 Mbit/s para FM ancha. Si el Wi-Fi se
detiene un segundo, el flujo llega tarde y la cascada se arrastra. Un servidor que filtra y diezma junto al dongle
envía de 5 a 20 veces menos, y puede resintonizar dentro de la banda capturada (unos 800 kHz con la tasa por
defecto) sin tocar el hardware.

<a id="p2-2"></a>
## 2.2 Diseño

```
RTL-SDR --USB--> rtl_tcp (versión RTL-SDR Blog, sin cambios, GPL)
                   | localhost, 1.024 MS/s (-r), IQ de 8 bits
                   v
              rtl_tcp_plus (BSD-3)  --Wi-Fi-->  clientes SpyServer
                 u8 -> float
                 sintonizador por software (NCO)   src/nco.c
                 diezmadores half-band             src/decimator.c
```

`rtl_tcp` sigue siendo un programa aparte a propósito: lleva la `librtlsdr` GPL, y hablarle por un socket deja este
código bajo su propia licencia. El HF del V4 funciona porque la versión Blog de `rtl_tcp` maneja el convertidor.

| Archivo | Qué hace |
|---|---|
| `src/main.c` | Opciones y arranque. |
| `src/rtlsrc.c` | El dongle por `rtl_tcp`: conecta, lee el saludo de 12 bytes, envía comandos, lee IQ. |
| `src/nco.c` | Sintonizador por software: baja a 0 Hz una señal dentro de la banda capturada; la fase continúa, así que resintonizar no hace clic. |
| `src/decimator.c` | Cascada de 1 a 8 etapas half-band de dividir entre 2; el filtro conserva su estado, así que cualquier tamaño de bloque da el mismo flujo. |
| `src/spyserver.c` | El protocolo SpyServer, el hilo del flujo y la cola hacia el cliente. |

<a id="p2-3"></a>
## 2.3 Camino de la señal

1. Lee bloques de 16384 bytes (8192 muestras complejas) de IQ sin signo de 8 bits desde `rtl_tcp`.
2. Convierte a float, de -1 a 1 aproximadamente.
3. Mezcla con el NCO: la señal que quieres pasa a 0 Hz.
4. Diezma entre 2 tantas veces como pidió el cliente (hasta 7 etapas).
5. Envía IQ de 8 o 16 bits, con la ganancia digital que fijó el cliente.

La tasa de IQ enviada es la del dongle desplazada a la derecha por las etapas: 1.024 MS/s da 512, 256, 128 kS/s, etc.

<a id="p2-4"></a>
## 2.4 Ventana y resintonía

El dongle corre a una tasa fija (1.024 MS/s salvo que se indique otra) y se queda donde está mientras el cliente se
mueve dentro de ella; ese movimiento es el mezclador por software. La ventana útil es el 39 % de la tasa del dongle a
cada lado del centro, y el dongle se sintoniza a 1/8 de esa tasa de distancia de la señal que quieres, para que su
pico de continua quede fuera del camino. El dongle solo se resintoniza cuando la señal se acerca al borde de la ventana.

`-r` fija la tasa del dongle. Con 2.048 MS/s el sintonizador deja pasar unos 2 MHz, así que las emisoras fuertes
alrededor de la que escuchas lo sobrecargan. Medido con una emisora local de FM débil junto a una fuerte
(RTL-SDR Blog V4, tres corridas cada una):

| Tasa del dongle | Caídas de la envolvente | Desviación estándar de la señal FM |
|---|---|---|
| 2.048 MS/s | 6.9 a 7.1 % | 82 kHz (sobre todo ruido) |
| 1.024 MS/s | 2.3 a 2.4 % | 39 kHz |

El costo de la tasa menor es una ventana de unos 800 kHz en lugar de 1.6 MHz antes de resintonizar el dongle, lo
que sirve para HF y bandas de radioaficionados.

<a id="p2-5"></a>
## 2.5 Protocolos

**Hacia el dongle (`rtl_tcp`):** un comando es un byte y un valor de 32 bits en big endian.

| Byte | Comando |
|---|---|
| `0x01` | Frecuencia |
| `0x02` | Tasa de muestreo |
| `0x03` | Modo de ganancia (1 = manual) |
| `0x05` | Corrección de frecuencia (ppm) |
| `0x08` | Modo AGC |
| `0x0d` | Ganancia del sintonizador por índice |
| `0x0e` | Bias tee (definido, no se usa) |

**Hacia los clientes (SpyServer):** versión 2.0.1700 (el código escribe `(2 << 24) | 1700`), little endian. El cliente
dice HELLO; el servidor responde DEVICE_INFO (tipo de dispositivo 3, RTL-SDR) y CLIENT_SYNC; el cliente envía
ajustes (formato de IQ, frecuencia, diezmado, ganancia, ganancia digital, transmisión activa); regresan los mensajes
de IQ (tipo 100 de 8 bits, 101 de 16 bits). Se responde el PING. Hay un cliente a la vez; el flujo tiene una cola, y
un cliente que no alcanza recibe los datos más nuevos en lugar de un retraso cada vez mayor (los bloques descartados
se cuentan y se anotan cuando se va).

<a id="p2-6"></a>
## 2.6 Opciones

| Opción | Significado | Por defecto |
|---|---|---|
| `-p port` | Dónde se conectan los clientes SpyServer | 5555 |
| `-H host` | Equipo del `rtl_tcp` que tiene el dongle | 127.0.0.1 |
| `-P port` | Su puerto | 1234 |
| `-g step` | Paso fijo de ganancia del sintonizador; automática si se omite | automática |
| `-r rate` | Tasa de muestreo del dongle, de 225001 a 2400000 | 1024000 |
| `-G steps` | Cuántos pasos de ganancia tiene el sintonizador | 29 (R820T, R828D) |
| `-c ppm` | Corrección de frecuencia, enviada al inicio | 0 |
| `-f hz` | Frecuencia con la que empieza | 98000000 |
| `-m hz`, `-M hz` | Frecuencia mínima y máxima sintonizable | 500000 y 1766000000 |

<a id="p2-7"></a>
## 2.7 Estado

| Pieza | Estado |
|---|---|
| Cascada de diezmadores half-band (1 a 8 etapas de dividir entre 2) | hecho, medido |
| Sintonizador por software (NCO) | hecho |
| Leer `rtl_tcp` por localhost | hecho, probado contra un `rtl_tcp` falso |
| Protocolo SpyServer: hello, info del dispositivo, sync, ping, ajustes, IQ de 8 y 16 bits | hecho, probado con un cliente de prueba y con DX Pocket |
| Paso de ganancia, fijo o automático, enviado a `rtl_tcp` | hecho; usa el comando `set tuner gain by index` (0x0d) de rtl_tcp, visto funcionando en la versión Blog de `rtl_tcp` (el nivel sube unos 20 dB del paso 0 al 28 en 40 m) |
| ppm (`-c`) | enviado al inicio |
| Bias tee, varios clientes, una FFT ancha para la cascada | sin hacer |
| RTL-SDR Blog V4 real, desde otra máquina de la red local (2026-12-22) | funciona: FM, 40 m, WWV 10 MHz (portadora en +8 Hz), 20 m; 256 kS/s estables con pausas de 90 ms como máximo |
| Corriendo en una placa Linux ARM64, uso de CPU ahí | no medido |

<a id="p2-8"></a>
## 2.8 Mediciones

Señales de prueba por el camino de 2.048 MS/s a 256 kS/s (3 etapas):

| Qué | Resultado |
|---|---|
| Tono dentro de la banda de paso (90 kHz) | 0.000 dB |
| Alias que entra desde 170 kHz | -84.5 dB |
| Alias que entra desde 600 kHz | -150 dB |
| Vecina 20 dB más fuerte, tras sintonizar | -65 dB bajo la señal buscada (85 dB de rechazo) |
| Cualquier tamaño de bloque | salida idéntica |
| CPU, camino completo, 2.048 MS/s de entrada | cerca del 1 % de un núcleo Apple-silicon; **no medido en una placa ARM** |

El servidor completo, con un cliente conectado, usó cerca del 1.5 % de un núcleo y 1.6 MB de memoria en esa Mac.
Son tonos sintéticos, no señales de antena.

<a id="p2-9"></a>
## 2.9 Compilar y probar

```
make                 # build/rtl_tcp_plus
sudo make install    # /usr/local/bin/rtl_tcp_plus (PREFIX=... para cambiarlo)
make test            # pruebas unitarias del filtro y del sintonizador
make bench           # costo de CPU del camino de la señal
python3 tests/spy_test.py [tasa del dongle]   # toda la cadena contra un rtl_tcp falso (necesita python3 y numpy)
```

`tests/fake_rtl_tcp.py` es el dongle falso que usa esa prueba. Licencia: BSD de 3 cláusulas.
