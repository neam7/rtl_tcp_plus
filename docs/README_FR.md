<p align="center">
<a href="../README.md">English</a> ·
<a href="README_ES.md">Español</a> ·
<a href="README_IT.md">Italiano</a> ·
<b>Français</b> ·
<a href="README_PT.md">Português</a> ·
<a href="README_JA.md">日本語</a> ·
<a href="README_ZH.md">中文</a>
</p>

# rtl_tcp_plus

Un serveur de diffusion pour le RTL-SDR (y compris le RTL-SDR Blog V4 en HF) qui envoie une **tranche étroite et
déjà filtrée** de la bande au lieu de tout l'IQ brut, comme le fait SpyServer. Le but est un récepteur distant qui
reste fluide en Wi-Fi et atteint toutes les bandes que la clé sait recevoir, pour
[DX Pocket](../../DXPocket) et tout autre client SpyServer.

Licence : BSD à 3 clauses (voir `LICENSE`). Écrit de zéro ; aucun code d'autres projets n'est utilisé.

## Sommaire

**[Partie 1 · Installer sous Linux](#p1)**
1. [Ce qu'il faut](#p1-1)
2. [Installer le pilote RTL-SDR Blog et `rtl_tcp`](#p1-2)
3. [Compiler et installer `rtl_tcp_plus`](#p1-3)
4. [Le lancer](#p1-4)
5. [Le garder actif](#p1-5)
6. [Connecter DX Pocket](#p1-6)
7. [Réseau et sécurité](#p1-7)
8. [Dépannage](#p1-8)

**[Partie 2 · Technique](#p2)**
1. [Pourquoi](#p2-1)
2. [Conception](#p2-2)
3. [Chemin du signal](#p2-3)
4. [Fenêtre et réaccord](#p2-4)
5. [Protocoles](#p2-5)
6. [Options](#p2-6)
7. [État](#p2-7)
8. [Mesures](#p2-8)
9. [Compiler et tester](#p2-9)

---

<a id="p1"></a>
# Partie 1 · Installer sous Linux

Les étapes valent pour Debian, Ubuntu et Raspberry Pi OS (`apt`) ; les noms de paquets pour Fedora et Arch sont
donnés aussi. Le serveur a été testé avec un vrai RTL-SDR Blog V4 depuis une autre machine du réseau local (voir
[État](#p2-7)). Les commandes Linux de cette partie suivent les instructions des pilotes et du `Makefile` du
projet ; elles n'ont pas toutes été relancées pour ce guide, signalez-le si l'une échoue.

<a id="p1-1"></a>
## 1.1 Ce qu'il faut

- Un ordinateur ou une carte Linux (une ARM64 comme le Raspberry Pi devrait convenir ; son usage du processeur
  **n'a pas été mesuré**), sur le même réseau que votre téléphone.
- Une clé RTL-SDR. Pour la HF (sous 28,8 MHz) sur le **RTL-SDR Blog V4**, il faut la version Blog du pilote.
- Un compilateur C, `make`, `git`, `cmake` et les en-têtes de `libusb`.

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
## 1.2 Installer le pilote RTL-SDR Blog et `rtl_tcp`

`rtl_tcp_plus` ne parle pas à la clé USB : il lit un `rtl_tcp` local, qui embarque la `librtlsdr` GPL. Utilisez le
fork **RTL-SDR Blog**, pour que le convertisseur du V4 (HF) fonctionne.

Si vous avez installé `rtl-sdr` depuis votre distribution, retirez-le d'abord, pour qu'il ne masque pas la version Blog :

```
sudo apt purge ^librtlsdr
sudo apt remove rtl-sdr
```

Puis compilez et installez le pilote Blog :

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

Empêchez le noyau de prendre la clé pour un récepteur TV, puis débranchez-la et rebranchez-la (ou redémarrez) :

```
echo 'blacklist dvb_usb_rtl28xxu' | sudo tee /etc/modprobe.d/blacklist-dvb_usb_rtl28xxu.conf
```

Vérifiez que la clé fonctionne :

```
rtl_test -t
```

<a id="p1-3"></a>
## 1.3 Compiler et installer `rtl_tcp_plus`

```
git clone https://github.com/neam7/rtl_tcp_plus.git
cd rtl_tcp_plus
make                  # build/rtl_tcp_plus
make test             # tests unitaires du filtre et de l'accordeur
sudo make install     # /usr/local/bin/rtl_tcp_plus   (PREFIX=... pour le changer)
```

Il ne faut qu'un compilateur C, `libm` et pthreads.

<a id="p1-4"></a>
## 1.4 Le lancer

Deux programmes, dans deux terminaux (ou laissez [le superviseur](#p1-5) le faire) :

```
rtl_tcp -a 127.0.0.1 -p 1234      # la clé ; joignable seulement depuis cette machine
rtl_tcp_plus -p 5555              # les clients SpyServer se connectent ici
```

`rtl_tcp_plus -h` liste les options ([Options](#p2-6)). La clé n'est ouverte que pendant qu'un client reçoit. Il
sert **un client à la fois** ; un deuxième attend que le premier parte.

<a id="p1-5"></a>
## 1.5 Le garder actif

`contrib/rtl-tcp-monitor.sh` lance ensemble `rtl_tcp` (en local seulement) et `rtl_tcp_plus`, et relance les deux
au bout de 10 s si l'un tombe. Copiez-le, modifiez les chemins en tête (`RTL_TCP`, `RTL_TCP_PLUS` et **`LOG`**, qui
pointe vers le dossier personnel de l'auteur) et rendez-le exécutable :

```
sudo install -m 755 contrib/rtl-tcp-monitor.sh /usr/local/bin/rtl-tcp-monitor.sh
```

Pour le lancer au démarrage, une unité `systemd` (un exemple, non testé ici), enregistrée sous
`/etc/systemd/system/rtl-tcp-plus.service` :

```
[Unit]
Description=rtl_tcp et rtl_tcp_plus pour DX Pocket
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

Le script demande `bash` 4.3 ou plus récent (`wait -n`).

<a id="p1-6"></a>
## 1.6 Connecter DX Pocket

Dans DX Pocket, ouvrez **Remote SDR**, choisissez la touche **Airspy** (SpyServer) et saisissez l'adresse de
l'ordinateur, par exemple `spy://192.168.1.50:5555` ou `192.168.1.50:5555`. N'utilisez pas la touche RTL-SDR
(`rtl://`) : elle sert pour un simple `rtl_tcp`, sans ce serveur.

<a id="p1-7"></a>
## 1.7 Réseau et sécurité

- `rtl_tcp_plus` écoute sur **toutes** les interfaces de l'ordinateur et n'a **ni mot de passe ni chiffrement**.
  Utilisez-le sur votre réseau domestique, ou via un VPN comme WireGuard. **Ne redirigez pas le port 5555 sur votre box.**
- `rtl_tcp` doit rester sur `127.0.0.1`, pour que le flux brut ne soit pas exposé.
- Si vous utilisez un pare-feu, n'ouvrez le port qu'à votre réseau, par exemple avec `ufw` :

```
sudo ufw allow from 192.168.1.0/24 to any port 5555 proto tcp
```

<a id="p1-8"></a>
## 1.8 Dépannage

| Symptôme | À vérifier |
|---|---|
| `rtl_test` dit `usb_claim_interface error -6` ou ne trouve pas d'appareil | Le pilote du noyau a pris la clé : faites le `blacklist` de l'étape 1.2, débranchez et rebranchez la clé, ou redémarrez. |
| Ne marche qu'en root | Les règles udev manquent : copiez `rtl-sdr.rules` dans `/etc/udev/rules.d/` et rebranchez la clé. |
| Pas de HF sur un V4 | Vous utilisez le `rtl_tcp` de la distribution, pas celui de Blog. Vérifiez avec `which rtl_tcp` et réinstallez comme en 1.2. |
| DX Pocket ne se connecte pas | Est-il lancé ? `ss -ltnp \| grep -E '1234\|5555'` doit montrer les deux ports. Même réseau ? Pare-feu ? |
| Le son saccade ou la cascade traîne | Gardez le `-r 1024000` par défaut. Avec un Wi-Fi faible, rapprochez l'ordinateur ou utilisez un câble. |
| Un deuxième téléphone ne se connecte pas | Un client à la fois : attendez que le premier parte. |

---

<a id="p2"></a>
# Partie 2 · Technique

<a id="p2-1"></a>
## 2.1 Pourquoi

`rtl_tcp` envoie chaque échantillon que produit la clé : 3,8 Mbit/s à 240 kHz et 15 Mbit/s pour la FM large. Si le
Wi-Fi s'arrête une seconde, le flux arrive en retard et la cascade rampe. Un serveur qui filtre et décime à côté de
la clé envoie 5 à 20 fois moins, et peut se réaccorder dans la bande capturée (environ 800 kHz au débit par défaut)
sans toucher au matériel.

<a id="p2-2"></a>
## 2.2 Conception

```
RTL-SDR --USB--> rtl_tcp (version RTL-SDR Blog, inchangée, GPL)
                   | localhost, 1.024 MS/s (-r), IQ 8 bits
                   v
              rtl_tcp_plus (BSD-3)  --Wi-Fi-->  clients SpyServer
                 u8 -> float
                 accordeur logiciel (NCO)    src/nco.c
                 décimateurs half-band       src/decimator.c
```

`rtl_tcp` reste un programme séparé exprès : il contient la `librtlsdr` GPL, et lui parler par un socket laisse ce
code sous sa propre licence. La HF du V4 fonctionne parce que la version Blog de `rtl_tcp` pilote le convertisseur.

| Fichier | Rôle |
|---|---|
| `src/main.c` | Options et démarrage. |
| `src/rtlsrc.c` | La clé via `rtl_tcp` : connexion, lecture du message d'accueil de 12 octets, envoi des commandes, lecture de l'IQ. |
| `src/nco.c` | Accordeur logiciel : ramène à 0 Hz un signal de la bande capturée ; la phase continue, donc réaccorder ne fait pas de clic. |
| `src/decimator.c` | Cascade de 1 à 8 étages half-band de division par 2 ; le filtre garde son état, donc toute taille de bloc donne le même flux. |
| `src/spyserver.c` | Le protocole SpyServer, le fil du flux et la file vers le client. |

<a id="p2-3"></a>
## 2.3 Chemin du signal

1. Lit des blocs de 16384 octets (8192 échantillons complexes) d'IQ 8 bits non signé depuis `rtl_tcp`.
2. Convertit en float, environ de -1 à 1.
3. Mélange avec le NCO : le signal voulu passe à 0 Hz.
4. Décime par 2 autant de fois que le client l'a demandé (jusqu'à 7 étages).
5. Envoie de l'IQ 8 ou 16 bits, avec le gain numérique réglé par le client.

Le débit d'IQ envoyé est celui de la clé décalé à droite des étages : 1.024 MS/s donne 512, 256, 128 kS/s, etc.

<a id="p2-4"></a>
## 2.4 Fenêtre et réaccord

La clé tourne à un débit fixe (1.024 MS/s sauf indication contraire) et reste où elle est pendant que le client se
déplace à l'intérieur ; ce déplacement est le mélangeur logiciel. La fenêtre utile est 39 % du débit de la clé de
chaque côté du centre, et la clé est accordée à 1/8 de ce débit du signal voulu, pour que son pic de continu reste
hors du chemin. La clé n'est réaccordée que lorsque le signal approche du bord de la fenêtre.

`-r` fixe le débit de la clé. À 2.048 MS/s l'accordeur laisse passer environ 2 MHz, donc les stations fortes autour
de celle que vous écoutez le surchargent. Mesuré avec une station FM locale faible à côté d'une forte
(RTL-SDR Blog V4, trois essais chacun) :

| Débit de la clé | Creux de l'enveloppe | Écart type du signal FM |
|---|---|---|
| 2.048 MS/s | 6,9 à 7,1 % | 82 kHz (surtout du bruit) |
| 1.024 MS/s | 2,3 à 2,4 % | 39 kHz |

Le prix du débit plus bas est une fenêtre d'environ 800 kHz au lieu de 1,6 MHz avant de réaccorder la clé, ce qui
convient à la HF et aux bandes radioamateur.

<a id="p2-5"></a>
## 2.5 Protocoles

**Vers la clé (`rtl_tcp`) :** une commande est un octet et une valeur de 32 bits en big endian.

| Octet | Commande |
|---|---|
| `0x01` | Fréquence |
| `0x02` | Débit d'échantillonnage |
| `0x03` | Mode de gain (1 = manuel) |
| `0x05` | Correction de fréquence (ppm) |
| `0x08` | Mode AGC |
| `0x0d` | Gain de l'accordeur par indice |
| `0x0e` | Bias tee (défini, non utilisé) |

**Vers les clients (SpyServer) :** version 2.0.1700 (le code écrit `(2 << 24) | 1700`), little endian. Le client dit
HELLO ; le serveur répond DEVICE_INFO (type d'appareil 3, RTL-SDR) et CLIENT_SYNC ; le client envoie les réglages
(format IQ, fréquence, décimation, gain, gain numérique, diffusion active) ; les messages IQ (type 100 en 8 bits,
101 en 16 bits) reviennent. Le PING reçoit une réponse. Il y a un client à la fois ; le flux a une file, et un client
qui ne suit pas reçoit les données les plus récentes plutôt qu'un retard toujours plus long (les blocs écartés sont
comptés et notés quand il part).

<a id="p2-6"></a>
## 2.6 Options

| Option | Signification | Par défaut |
|---|---|---|
| `-p port` | Où se connectent les clients SpyServer | 5555 |
| `-H host` | Hôte du `rtl_tcp` qui a la clé | 127.0.0.1 |
| `-P port` | Son port | 1234 |
| `-g step` | Pas fixe de gain de l'accordeur ; automatique si omis | automatique |
| `-r rate` | Débit d'échantillonnage de la clé, de 225001 à 2400000 | 1024000 |
| `-G steps` | Nombre de pas de gain de l'accordeur | 29 (R820T, R828D) |
| `-c ppm` | Correction de fréquence, envoyée au démarrage | 0 |
| `-f hz` | Fréquence de départ | 98000000 |
| `-m hz`, `-M hz` | Fréquence accordable minimale et maximale | 500000 et 1766000000 |

<a id="p2-7"></a>
## 2.7 État

| Élément | État |
|---|---|
| Cascade de décimateurs half-band (1 à 8 étages de division par 2) | fait, mesuré |
| Accordeur logiciel (NCO) | fait |
| Lecture de `rtl_tcp` via localhost | fait, testé contre un faux `rtl_tcp` |
| Protocole SpyServer : hello, infos appareil, sync, ping, réglages, IQ 8 et 16 bits | fait, testé avec un client de test et avec DX Pocket |
| Pas de gain, fixe ou automatique, transmis à `rtl_tcp` | fait ; utilise la commande `set tuner gain by index` (0x0d) de rtl_tcp, vue fonctionner sur la version Blog de `rtl_tcp` (le niveau monte d'environ 20 dB du pas 0 au 28 sur 40 m) |
| ppm (`-c`) | transmis au démarrage |
| Bias tee, plusieurs clients, une FFT large pour la cascade | pas fait |
| Vrai RTL-SDR Blog V4, depuis une autre machine du LAN (2026-12-22) | fonctionne : FM, 40 m, WWV 10 MHz (porteuse à +8 Hz), 20 m ; 256 kS/s stables avec des pauses d'au plus 90 ms |
| Exécution sur une carte Linux ARM64, usage du processeur là-bas | non mesuré |

<a id="p2-8"></a>
## 2.8 Mesures

Signaux de test dans le chemin de 2.048 MS/s à 256 kS/s (3 étages) :

| Quoi | Résultat |
|---|---|
| Tonalité dans la bande passante (90 kHz) | 0,000 dB |
| Alias venant de 170 kHz | -84,5 dB |
| Alias venant de 600 kHz | -150 dB |
| Voisine 20 dB plus forte, après accord | -65 dB sous le signal voulu (85 dB de réjection) |
| Toute taille de bloc | sortie identique |
| CPU, chemin complet, 2.048 MS/s en entrée | environ 1 % d'un cœur Apple-silicon ; **non mesuré sur une carte ARM** |

Le serveur entier, avec un client connecté, a pris environ 1,5 % d'un cœur et 1,6 Mo de mémoire sur ce Mac.
Ce sont des tonalités synthétiques, pas des signaux d'antenne.

<a id="p2-9"></a>
## 2.9 Compiler et tester

```
make                 # build/rtl_tcp_plus
sudo make install    # /usr/local/bin/rtl_tcp_plus (PREFIX=... pour le changer)
make test            # tests unitaires du filtre et de l'accordeur
make bench           # coût en CPU du chemin du signal
python3 tests/spy_test.py [débit de la clé]   # toute la chaîne contre un faux rtl_tcp (python3 et numpy requis)
```

`tests/fake_rtl_tcp.py` est la fausse clé qu'utilise ce test. Licence : BSD à 3 clauses.
