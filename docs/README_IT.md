<p align="center">
<a href="../README.md">English</a> ·
<a href="README_ES.md">Español</a> ·
<b>Italiano</b> ·
<a href="README_FR.md">Français</a> ·
<a href="README_PT.md">Português</a> ·
<a href="README_JA.md">日本語</a> ·
<a href="README_ZH.md">中文</a>
</p>

# rtl_tcp_plus

Un server di streaming per l'RTL-SDR (compreso l'RTL-SDR Blog V4 in HF) che invia una **fetta stretta e già
filtrata** della banda invece di tutto l'IQ grezzo, come fa SpyServer. L'obiettivo è un ricevitore remoto che
resti fluido via Wi-Fi e raggiunga tutte le bande che il dongle può ricevere, per
[DX Pocket](../../DXPocket) e per qualsiasi altro client SpyServer.

Licenza: BSD a 3 clausole (vedi `LICENSE`). Scritto da zero; non usa codice di altri progetti.

## Indice

**[Parte 1 · Installare su Linux](#p1)**
1. [Cosa serve](#p1-1)
2. [Installare il driver RTL-SDR Blog e `rtl_tcp`](#p1-2)
3. [Compilare e installare `rtl_tcp_plus`](#p1-3)
4. [Avviarlo](#p1-4)
5. [Tenerlo sempre attivo](#p1-5)
6. [Collegare DX Pocket](#p1-6)
7. [Rete e sicurezza](#p1-7)
8. [Risoluzione dei problemi](#p1-8)

**[Parte 2 · Tecnica](#p2)**
1. [Perché](#p2-1)
2. [Struttura](#p2-2)
3. [Percorso del segnale](#p2-3)
4. [Finestra e risintonia](#p2-4)
5. [Protocolli](#p2-5)
6. [Opzioni](#p2-6)
7. [Stato](#p2-7)
8. [Misure](#p2-8)
9. [Compilare e provare](#p2-9)

---

<a id="p1"></a>
# Parte 1 · Installare su Linux

I passaggi sono per Debian, Ubuntu e Raspberry Pi OS (`apt`); sono indicati anche i nomi dei pacchetti per Fedora e
Arch. Il server è stato provato con un RTL-SDR Blog V4 reale da un'altra macchina della rete locale (vedi
[Stato](#p2-7)). I comandi Linux di questa parte seguono le istruzioni dei driver e del `Makefile` del progetto;
non sono stati rieseguiti tutti per questa guida, quindi segnala se uno fallisce.

<a id="p1-1"></a>
## 1.1 Cosa serve

- Un computer o una scheda Linux (una ARM64 come il Raspberry Pi dovrebbe andare; il suo uso della CPU **non è
  stato misurato**), nella stessa rete del telefono.
- Un dongle RTL-SDR. Per l'HF (sotto i 28,8 MHz) sull'**RTL-SDR Blog V4** serve la versione Blog del driver.
- Un compilatore C, `make`, `git`, `cmake` e le intestazioni di `libusb`.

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
## 1.2 Installare il driver RTL-SDR Blog e `rtl_tcp`

`rtl_tcp_plus` non parla con il dongle USB: legge un `rtl_tcp` locale, che contiene la `librtlsdr` GPL. Usa il
fork **RTL-SDR Blog**, così il convertitore del V4 (HF) funziona.

Se hai installato `rtl-sdr` dalla tua distribuzione, rimuovilo prima, perché non nasconda la versione Blog:

```
sudo apt purge ^librtlsdr
sudo apt remove rtl-sdr
```

Poi compila e installa il driver Blog:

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

Impedisci al kernel di prendere il dongle come TV; poi scollegalo e ricollegalo (o riavvia):

```
echo 'blacklist dvb_usb_rtl28xxu' | sudo tee /etc/modprobe.d/blacklist-dvb_usb_rtl28xxu.conf
```

Verifica che il dongle funzioni:

```
rtl_test -t
```

<a id="p1-3"></a>
## 1.3 Compilare e installare `rtl_tcp_plus`

```
git clone https://github.com/neam7/rtl_tcp_plus.git
cd rtl_tcp_plus
make                  # build/rtl_tcp_plus
make test             # test unitari del filtro e del sintonizzatore
sudo make install     # /usr/local/bin/rtl_tcp_plus   (PREFIX=... per cambiarlo)
```

Servono solo un compilatore C, `libm` e pthreads.

<a id="p1-4"></a>
## 1.4 Avviarlo

Due programmi, in due terminali (oppure lascia che li avvii [il supervisore](#p1-5)):

```
rtl_tcp -a 127.0.0.1 -p 1234      # il dongle; raggiungibile solo da questa macchina
rtl_tcp_plus -p 5555              # qui si collegano i client SpyServer
```

`rtl_tcp_plus -h` elenca le opzioni ([Opzioni](#p2-6)). Il dongle si apre solo mentre un client riceve. Serve
**un client alla volta**; un secondo aspetta che il primo esca.

<a id="p1-5"></a>
## 1.5 Tenerlo sempre attivo

`contrib/rtl-tcp-monitor.sh` avvia insieme `rtl_tcp` (solo locale) e `rtl_tcp_plus` e riavvia entrambi dopo 10 s
se uno dei due si ferma. Copialo, modifica i percorsi all'inizio (`RTL_TCP`, `RTL_TCP_PLUS` e **`LOG`**, che punta
alla cartella personale dell'autore) e rendilo eseguibile:

```
sudo install -m 755 contrib/rtl-tcp-monitor.sh /usr/local/bin/rtl-tcp-monitor.sh
```

Per avviarlo all'accensione, un'unità `systemd` (un esempio, non provato qui), salvata come
`/etc/systemd/system/rtl-tcp-plus.service`:

```
[Unit]
Description=rtl_tcp e rtl_tcp_plus per DX Pocket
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

Lo script richiede `bash` 4.3 o successivo (`wait -n`).

<a id="p1-6"></a>
## 1.6 Collegare DX Pocket

In DX Pocket apri **Remote SDR**, scegli il tasto **Airspy** (SpyServer) e scrivi l'indirizzo del computer, per
esempio `spy://192.168.1.50:5555` oppure `192.168.1.50:5555`. Non usare il tasto RTL-SDR (`rtl://`): quello serve
per un semplice `rtl_tcp`, senza questo server.

<a id="p1-7"></a>
## 1.7 Rete e sicurezza

- `rtl_tcp_plus` ascolta su **tutte** le interfacce del computer e **non ha password né cifratura**. Usalo nella
  rete di casa, oppure tramite una VPN come WireGuard. **Non inoltrare la porta 5555 sul router.**
- `rtl_tcp` deve restare su `127.0.0.1`, così il flusso grezzo non è esposto.
- Se usi un firewall, apri la porta solo alla tua rete, per esempio con `ufw`:

```
sudo ufw allow from 192.168.1.0/24 to any port 5555 proto tcp
```

<a id="p1-8"></a>
## 1.8 Risoluzione dei problemi

| Sintomo | Cosa controllare |
|---|---|
| `rtl_test` dice `usb_claim_interface error -6` o non trova il dispositivo | Il driver del kernel ha il dongle: fai il `blacklist` del passo 1.2, scollega e ricollega il dongle, oppure riavvia. |
| Funziona solo come root | Mancano le regole udev: copia `rtl-sdr.rules` in `/etc/udev/rules.d/` e ricollega il dongle. |
| Niente HF su un V4 | Stai usando l'`rtl_tcp` della distribuzione, non quello Blog. Controlla con `which rtl_tcp` e reinstalla come in 1.2. |
| DX Pocket non si collega | È in esecuzione? `ss -ltnp \| grep -E '1234\|5555'` deve mostrare entrambe le porte. Stessa rete? Firewall? |
| L'audio scatta o la cascata è lenta | Lascia il `-r 1024000` predefinito. Con un Wi-Fi debole avvicina il computer o usa un cavo. |
| Un secondo telefono non si collega | Un client alla volta: aspetta che il primo esca. |

---

<a id="p2"></a>
# Parte 2 · Tecnica

<a id="p2-1"></a>
## 2.1 Perché

`rtl_tcp` invia ogni campione che il dongle produce: 3,8 Mbit/s a 240 kHz e 15 Mbit/s per la FM larga. Se il
Wi-Fi si ferma per un secondo, il flusso arriva in ritardo e la cascata striscia. Un server che filtra e decima
accanto al dongle invia da 5 a 20 volte meno, e può risintonizzarsi dentro la banda catturata (circa 800 kHz con
la frequenza predefinita) senza toccare l'hardware.

<a id="p2-2"></a>
## 2.2 Struttura

```
RTL-SDR --USB--> rtl_tcp (versione RTL-SDR Blog, invariata, GPL)
                   | localhost, 1.024 MS/s (-r), IQ a 8 bit
                   v
              rtl_tcp_plus (BSD-3)  --Wi-Fi-->  client SpyServer
                 u8 -> float
                 sintonizzatore software (NCO)   src/nco.c
                 decimatori half-band            src/decimator.c
```

`rtl_tcp` resta di proposito un programma separato: contiene la `librtlsdr` GPL, e parlargli tramite un socket
lascia questo codice sotto la sua licenza. L'HF del V4 funziona perché la versione Blog di `rtl_tcp` gestisce il
convertitore.

| File | Cosa fa |
|---|---|
| `src/main.c` | Opzioni e avvio. |
| `src/rtlsrc.c` | Il dongle tramite `rtl_tcp`: si collega, legge il saluto di 12 byte, invia comandi, legge IQ. |
| `src/nco.c` | Sintonizzatore software: porta a 0 Hz un segnale dentro la banda catturata; la fase prosegue, quindi risintonizzare non fa clic. |
| `src/decimator.c` | Cascata da 1 a 8 stadi half-band di divisione per 2; il filtro conserva il suo stato, quindi qualsiasi dimensione di blocco dà lo stesso flusso. |
| `src/spyserver.c` | Il protocollo SpyServer, il thread del flusso e la coda verso il client. |

<a id="p2-3"></a>
## 2.3 Percorso del segnale

1. Legge blocchi di 16384 byte (8192 campioni complessi) di IQ a 8 bit senza segno da `rtl_tcp`.
2. Converte in float, circa da -1 a 1.
3. Mescola con l'NCO: il segnale voluto va a 0 Hz.
4. Decima per 2 tante volte quante ne ha chieste il client (fino a 7 stadi).
5. Invia IQ a 8 o 16 bit, con il guadagno digitale impostato dal client.

La frequenza di IQ inviata è quella del dongle spostata a destra degli stadi: 1.024 MS/s dà 512, 256, 128 kS/s e così via.

<a id="p2-4"></a>
## 2.4 Finestra e risintonia

Il dongle gira a una frequenza fissa (1.024 MS/s salvo diversa indicazione) e resta dov'è mentre il client si muove
al suo interno; il movimento è il mixer software. La finestra utile è il 39 % della frequenza del dongle per lato
rispetto al centro, e il dongle è sintonizzato a 1/8 di quella frequenza dal segnale voluto, così il suo picco in
continua resta fuori mano. Il dongle viene risintonizzato solo quando il segnale si avvicina al bordo della finestra.

`-r` imposta la frequenza del dongle. Con 2.048 MS/s il sintonizzatore lascia passare circa 2 MHz, quindi le
emittenti forti attorno a quella che ascolti lo sovraccaricano. Misurato con una emittente FM locale debole accanto
a una forte (RTL-SDR Blog V4, tre prove ciascuna):

| Frequenza del dongle | Cali dell'inviluppo | Deviazione standard del segnale FM |
|---|---|---|
| 2.048 MS/s | 6,9 – 7,1 % | 82 kHz (soprattutto rumore) |
| 1.024 MS/s | 2,3 – 2,4 % | 39 kHz |

Il prezzo della frequenza più bassa è una finestra di circa 800 kHz invece di 1,6 MHz prima di risintonizzare il
dongle, che va bene per l'HF e le bande radioamatoriali.

<a id="p2-5"></a>
## 2.5 Protocolli

**Verso il dongle (`rtl_tcp`):** un comando è un byte e un valore a 32 bit in big endian.

| Byte | Comando |
|---|---|
| `0x01` | Frequenza |
| `0x02` | Frequenza di campionamento |
| `0x03` | Modo di guadagno (1 = manuale) |
| `0x05` | Correzione di frequenza (ppm) |
| `0x08` | Modo AGC |
| `0x0d` | Guadagno del sintonizzatore per indice |
| `0x0e` | Bias tee (definito, non usato) |

**Verso i client (SpyServer):** versione 2.0.1700 (il codice scrive `(2 << 24) | 1700`), little endian. Il client
dice HELLO; il server risponde DEVICE_INFO (tipo di dispositivo 3, RTL-SDR) e CLIENT_SYNC; il client invia le
impostazioni (formato IQ, frequenza, decimazione, guadagno, guadagno digitale, streaming attivo); tornano i messaggi
IQ (tipo 100 a 8 bit, 101 a 16 bit). Il PING riceve risposta. C'è un client alla volta; il flusso ha una coda, e un
client che non sta al passo riceve i dati più recenti invece di un ritardo sempre più lungo (i blocchi scartati
vengono contati e annotati quando se ne va).

<a id="p2-6"></a>
## 2.6 Opzioni

| Opzione | Significato | Predefinito |
|---|---|---|
| `-p port` | Dove si collegano i client SpyServer | 5555 |
| `-H host` | Host dell'`rtl_tcp` che ha il dongle | 127.0.0.1 |
| `-P port` | La sua porta | 1234 |
| `-g step` | Passo fisso di guadagno del sintonizzatore; automatico se omesso | automatico |
| `-r rate` | Frequenza di campionamento del dongle, da 225001 a 2400000 | 1024000 |
| `-G steps` | Quanti passi di guadagno ha il sintonizzatore | 29 (R820T, R828D) |
| `-c ppm` | Correzione di frequenza, inviata all'avvio | 0 |
| `-f hz` | Frequenza di partenza | 98000000 |
| `-m hz`, `-M hz` | Frequenza minima e massima sintonizzabile | 500000 e 1766000000 |

<a id="p2-7"></a>
## 2.7 Stato

| Elemento | Stato |
|---|---|
| Cascata di decimatori half-band (da 1 a 8 stadi di divisione per 2) | fatto, misurato |
| Sintonizzatore software (NCO) | fatto |
| Lettura di `rtl_tcp` via localhost | fatto, provato con un `rtl_tcp` finto |
| Protocollo SpyServer: hello, info dispositivo, sync, ping, impostazioni, IQ a 8 e 16 bit | fatto, provato con un client di prova e con DX Pocket |
| Passo di guadagno, fisso o automatico, inoltrato a `rtl_tcp` | fatto; usa il comando `set tuner gain by index` (0x0d) di rtl_tcp, visto funzionare sulla versione Blog di `rtl_tcp` (il livello sale di circa 20 dB dal passo 0 al 28 sui 40 m) |
| ppm (`-c`) | inoltrato all'avvio |
| Bias tee, più client, una FFT larga per la cascata | non fatto |
| RTL-SDR Blog V4 reale, da un'altra macchina della LAN (2026-12-22) | funziona: FM, 40 m, WWV 10 MHz (portante a +8 Hz), 20 m; 256 kS/s stabili con pause di al massimo 90 ms |
| In esecuzione su una scheda Linux ARM64, uso della CPU lì | non misurato |

<a id="p2-8"></a>
## 2.8 Misure

Segnali di prova nel percorso da 2.048 MS/s a 256 kS/s (3 stadi):

| Cosa | Risultato |
|---|---|
| Tono dentro la banda passante (90 kHz) | 0,000 dB |
| Alias che entra da 170 kHz | -84,5 dB |
| Alias che entra da 600 kHz | -150 dB |
| Vicina più forte di 20 dB, dopo la sintonia | -65 dB sotto il segnale voluto (85 dB di reiezione) |
| Qualsiasi dimensione di blocco | uscita identica |
| CPU, percorso completo, 2.048 MS/s in ingresso | circa l'1 % di un core Apple-silicon; **non misurato su una scheda ARM** |

L'intero server, con un client collegato, ha usato circa l'1,5 % di un core e 1,6 MB di memoria su quel Mac.
Sono toni sintetici, non segnali d'antenna.

<a id="p2-9"></a>
## 2.9 Compilare e provare

```
make                 # build/rtl_tcp_plus
sudo make install    # /usr/local/bin/rtl_tcp_plus (PREFIX=... per cambiarlo)
make test            # test unitari del filtro e del sintonizzatore
make bench           # costo di CPU del percorso del segnale
python3 tests/spy_test.py [frequenza del dongle]   # tutta la catena contro un rtl_tcp finto (servono python3 e numpy)
```

`tests/fake_rtl_tcp.py` è il dongle finto usato da quel test. Licenza: BSD a 3 clausole.
