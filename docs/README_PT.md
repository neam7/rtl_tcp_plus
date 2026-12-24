<p align="center">
<a href="../README.md">English</a> ·
<a href="README_ES.md">Español</a> ·
<a href="README_IT.md">Italiano</a> ·
<a href="README_FR.md">Français</a> ·
<b>Português</b> ·
<a href="README_JA.md">日本語</a> ·
<a href="README_ZH.md">中文</a>
</p>

# rtl_tcp_plus

Um servidor de transmissão para o RTL-SDR (incluindo o RTL-SDR Blog V4 em HF) que envia uma **fatia estreita e já
filtrada** da banda em vez de todo o IQ bruto, como faz o SpyServer. O objetivo é um receptor remoto que continue
fluido por Wi-Fi e alcance todas as bandas que o dongle recebe, para
[DX Pocket](../../DXPocket) e qualquer outro cliente SpyServer.

Licença: BSD de 3 cláusulas (veja `LICENSE`). Escrito do zero; não usa código de outros projetos.

## Índice

**[Parte 1 · Instalar no Linux](#p1)**
1. [O que você precisa](#p1-1)
2. [Instalar o driver RTL-SDR Blog e o `rtl_tcp`](#p1-2)
3. [Compilar e instalar o `rtl_tcp_plus`](#p1-3)
4. [Executar](#p1-4)
5. [Mantê-lo funcionando](#p1-5)
6. [Conectar o DX Pocket](#p1-6)
7. [Rede e segurança](#p1-7)
8. [Solução de problemas](#p1-8)

**[Parte 2 · Técnica](#p2)**
1. [Por quê](#p2-1)
2. [Projeto](#p2-2)
3. [Caminho do sinal](#p2-3)
4. [Janela e resintonia](#p2-4)
5. [Protocolos](#p2-5)
6. [Opções](#p2-6)
7. [Estado](#p2-7)
8. [Medições](#p2-8)
9. [Compilar e testar](#p2-9)

---

<a id="p1"></a>
# Parte 1 · Instalar no Linux

Os passos são para Debian, Ubuntu e Raspberry Pi OS (`apt`); também estão os nomes dos pacotes do Fedora e do
Arch. O servidor foi testado com um RTL-SDR Blog V4 real a partir de outra máquina da rede local (veja
[Estado](#p2-7)). Os comandos Linux desta parte seguem as instruções dos drivers e do `Makefile` do projeto;
nem todos foram executados de novo para este guia, então avise se algum falhar.

<a id="p1-1"></a>
## 1.1 O que você precisa

- Um computador ou placa com Linux (uma ARM64 como o Raspberry Pi deve servir; o uso de CPU dela **não foi
  medido**), na mesma rede do seu celular.
- Um dongle RTL-SDR. Para HF (abaixo de 28,8 MHz) no **RTL-SDR Blog V4** você precisa da versão Blog do driver.
- Um compilador C, `make`, `git`, `cmake` e os cabeçalhos da `libusb`.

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
## 1.2 Instalar o driver RTL-SDR Blog e o `rtl_tcp`

O `rtl_tcp_plus` não fala com o dongle USB: ele lê um `rtl_tcp` local, que leva a `librtlsdr` GPL. Use o fork
**RTL-SDR Blog**, para que o conversor do V4 (HF) funcione.

Se você instalou o `rtl-sdr` pela sua distribuição, remova-o antes, para que não esconda a versão Blog:

```
sudo apt purge ^librtlsdr
sudo apt remove rtl-sdr
```

Depois compile e instale o driver Blog:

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

Impeça o kernel de usar o dongle como TV; depois desconecte-o e conecte de novo (ou reinicie):

```
echo 'blacklist dvb_usb_rtl28xxu' | sudo tee /etc/modprobe.d/blacklist-dvb_usb_rtl28xxu.conf
```

Confira se o dongle funciona:

```
rtl_test -t
```

<a id="p1-3"></a>
## 1.3 Compilar e instalar o `rtl_tcp_plus`

```
git clone https://github.com/neam7/rtl_tcp_plus.git
cd rtl_tcp_plus
make                  # build/rtl_tcp_plus
make test             # testes unitários do filtro e do sintonizador
sudo make install     # /usr/local/bin/rtl_tcp_plus   (PREFIX=... para mudar)
```

Só precisa de um compilador C, `libm` e pthreads.

<a id="p1-4"></a>
## 1.4 Executar

Dois programas, em dois terminais (ou deixe [o supervisor](#p1-5) fazer isso):

```
rtl_tcp -a 127.0.0.1 -p 1234      # o dongle; só alcançável a partir desta máquina
rtl_tcp_plus -p 5555              # os clientes SpyServer se conectam aqui
```

`rtl_tcp_plus -h` lista as opções ([Opções](#p2-6)). O dongle só é aberto enquanto um cliente recebe. Atende
**um cliente por vez**; um segundo espera o primeiro sair.

<a id="p1-5"></a>
## 1.5 Mantê-lo funcionando

`contrib/rtl-tcp-monitor.sh` inicia juntos o `rtl_tcp` (só local) e o `rtl_tcp_plus` e inicia os dois de novo
após 10 s se um deles cair. Copie-o, edite os caminhos do início (`RTL_TCP`, `RTL_TCP_PLUS` e **`LOG`**, que
aponta para a pasta pessoal do autor) e torne-o executável:

```
sudo install -m 755 contrib/rtl-tcp-monitor.sh /usr/local/bin/rtl-tcp-monitor.sh
```

Para iniciá-lo com o sistema, uma unidade `systemd` (um exemplo, não testado aqui), salva como
`/etc/systemd/system/rtl-tcp-plus.service`:

```
[Unit]
Description=rtl_tcp e rtl_tcp_plus para o DX Pocket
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

O script precisa de `bash` 4.3 ou mais novo (`wait -n`).

<a id="p1-6"></a>
## 1.6 Conectar o DX Pocket

No DX Pocket abra **Remote SDR**, escolha a tecla **Airspy** (SpyServer) e digite o endereço do computador, por
exemplo `spy://192.168.1.50:5555` ou `192.168.1.50:5555`. Não use a tecla RTL-SDR (`rtl://`): essa é para um
`rtl_tcp` simples, sem este servidor.

<a id="p1-7"></a>
## 1.7 Rede e segurança

- O `rtl_tcp_plus` escuta em **todas** as interfaces do computador e **não tem senha nem criptografia**. Use-o na
  rede de casa, ou por uma VPN como o WireGuard. **Não redirecione a porta 5555 no roteador.**
- O `rtl_tcp` deve ficar em `127.0.0.1`, para que o fluxo bruto não fique exposto.
- Se usar firewall, abra a porta só para a sua rede, por exemplo com `ufw`:

```
sudo ufw allow from 192.168.1.0/24 to any port 5555 proto tcp
```

<a id="p1-8"></a>
## 1.8 Solução de problemas

| Sintoma | O que verificar |
|---|---|
| `rtl_test` diz `usb_claim_interface error -6` ou não acha o dispositivo | O driver do kernel está com o dongle: faça o `blacklist` do passo 1.2, desconecte e conecte o dongle, ou reinicie. |
| Só funciona como root | Faltam as regras udev: copie `rtl-sdr.rules` para `/etc/udev/rules.d/` e conecte o dongle de novo. |
| Sem HF em um V4 | Você está usando o `rtl_tcp` da distribuição, não o da Blog. Confira com `which rtl_tcp` e reinstale como em 1.2. |
| O DX Pocket não conecta | Está rodando? `ss -ltnp \| grep -E '1234\|5555'` deve mostrar as duas portas. Mesma rede? Firewall? |
| O som corta ou a cascata anda devagar | Deixe o `-r 1024000` padrão. Com Wi-Fi fraco, aproxime o computador ou use cabo. |
| Um segundo celular não conecta | Um cliente por vez: espere o primeiro sair. |

---

<a id="p2"></a>
# Parte 2 · Técnica

<a id="p2-1"></a>
## 2.1 Por quê

O `rtl_tcp` envia cada amostra que o dongle produz: 3,8 Mbit/s a 240 kHz e 15 Mbit/s para FM larga. Se o Wi-Fi
para por um segundo, o fluxo chega atrasado e a cascata se arrasta. Um servidor que filtra e dizima junto ao dongle
envia de 5 a 20 vezes menos, e pode ressintonizar dentro da banda capturada (cerca de 800 kHz na taxa padrão) sem
tocar no hardware.

<a id="p2-2"></a>
## 2.2 Projeto

```
RTL-SDR --USB--> rtl_tcp (versão RTL-SDR Blog, sem mudanças, GPL)
                   | localhost, 1.024 MS/s (-r), IQ de 8 bits
                   v
              rtl_tcp_plus (BSD-3)  --Wi-Fi-->  clientes SpyServer
                 u8 -> float
                 sintonizador por software (NCO)   src/nco.c
                 dizimadores half-band             src/decimator.c
```

O `rtl_tcp` continua sendo um programa à parte de propósito: ele leva a `librtlsdr` GPL, e falar com ele por um
socket mantém este código sob a sua própria licença. O HF do V4 funciona porque a versão Blog do `rtl_tcp`
controla o conversor.

| Arquivo | O que faz |
|---|---|
| `src/main.c` | Opções e início. |
| `src/rtlsrc.c` | O dongle pelo `rtl_tcp`: conecta, lê a saudação de 12 bytes, envia comandos, lê IQ. |
| `src/nco.c` | Sintonizador por software: leva a 0 Hz um sinal dentro da banda capturada; a fase continua, então ressintonizar não faz clique. |
| `src/decimator.c` | Cascata de 1 a 8 estágios half-band de divisão por 2; o filtro guarda seu estado, então qualquer tamanho de bloco dá o mesmo fluxo. |
| `src/spyserver.c` | O protocolo SpyServer, a thread do fluxo e a fila para o cliente. |

<a id="p2-3"></a>
## 2.3 Caminho do sinal

1. Lê blocos de 16384 bytes (8192 amostras complexas) de IQ de 8 bits sem sinal do `rtl_tcp`.
2. Converte para float, de -1 a 1 aproximadamente.
3. Mistura com o NCO: o sinal desejado vai para 0 Hz.
4. Dizima por 2 tantas vezes quanto o cliente pediu (até 7 estágios).
5. Envia IQ de 8 ou 16 bits, com o ganho digital definido pelo cliente.

A taxa de IQ enviada é a do dongle deslocada para a direita pelos estágios: 1.024 MS/s dá 512, 256, 128 kS/s etc.

<a id="p2-4"></a>
## 2.4 Janela e resintonia

O dongle roda numa taxa fixa (1.024 MS/s, salvo indicação) e fica onde está enquanto o cliente se move dentro dela;
esse movimento é o misturador por software. A janela útil é 39 % da taxa do dongle para cada lado do centro, e o
dongle é sintonizado a 1/8 dessa taxa de distância do sinal desejado, para que seu pico de contínua fique fora do
caminho. O dongle só é ressintonizado quando o sinal chega perto da borda da janela.

`-r` define a taxa do dongle. Com 2.048 MS/s o sintonizador deixa passar cerca de 2 MHz, então as estações fortes
ao redor da que você ouve o sobrecarregam. Medido com uma estação FM local fraca ao lado de uma forte
(RTL-SDR Blog V4, três execuções cada):

| Taxa do dongle | Quedas do envelope | Desvio padrão do sinal FM |
|---|---|---|
| 2.048 MS/s | 6,9 a 7,1 % | 82 kHz (principalmente ruído) |
| 1.024 MS/s | 2,3 a 2,4 % | 39 kHz |

O custo da taxa menor é uma janela de cerca de 800 kHz em vez de 1,6 MHz antes de ressintonizar o dongle, o que
serve para HF e bandas de radioamador.

<a id="p2-5"></a>
## 2.5 Protocolos

**Rumo ao dongle (`rtl_tcp`):** um comando é um byte e um valor de 32 bits em big endian.

| Byte | Comando |
|---|---|
| `0x01` | Frequência |
| `0x02` | Taxa de amostragem |
| `0x03` | Modo de ganho (1 = manual) |
| `0x05` | Correção de frequência (ppm) |
| `0x08` | Modo AGC |
| `0x0d` | Ganho do sintonizador por índice |
| `0x0e` | Bias tee (definido, não usado) |

**Rumo aos clientes (SpyServer):** versão 2.0.1700 (o código escreve `(2 << 24) | 1700`), little endian. O cliente
diz HELLO; o servidor responde DEVICE_INFO (tipo de dispositivo 3, RTL-SDR) e CLIENT_SYNC; o cliente envia os
ajustes (formato de IQ, frequência, dizimação, ganho, ganho digital, transmissão ativa); voltam as mensagens de IQ
(tipo 100 de 8 bits, 101 de 16 bits). O PING é respondido. Há um cliente por vez; o fluxo tem uma fila, e um cliente
que não acompanha recebe os dados mais novos em vez de um atraso cada vez maior (os blocos descartados são contados
e anotados quando ele sai).

<a id="p2-6"></a>
## 2.6 Opções

| Opção | Significado | Padrão |
|---|---|---|
| `-p port` | Onde os clientes SpyServer se conectam | 5555 |
| `-H host` | Host do `rtl_tcp` que tem o dongle | 127.0.0.1 |
| `-P port` | A porta dele | 1234 |
| `-g step` | Passo fixo de ganho do sintonizador; automático se omitido | automático |
| `-r rate` | Taxa de amostragem do dongle, de 225001 a 2400000 | 1024000 |
| `-G steps` | Quantos passos de ganho o sintonizador tem | 29 (R820T, R828D) |
| `-c ppm` | Correção de frequência, enviada no início | 0 |
| `-f hz` | Frequência inicial | 98000000 |
| `-m hz`, `-M hz` | Frequência mínima e máxima sintonizável | 500000 e 1766000000 |

<a id="p2-7"></a>
## 2.7 Estado

| Peça | Estado |
|---|---|
| Cascata de dizimadores half-band (1 a 8 estágios de divisão por 2) | feito, medido |
| Sintonizador por software (NCO) | feito |
| Leitura do `rtl_tcp` por localhost | feito, testado contra um `rtl_tcp` falso |
| Protocolo SpyServer: hello, info do dispositivo, sync, ping, ajustes, IQ de 8 e 16 bits | feito, testado com um cliente de teste e com o DX Pocket |
| Passo de ganho, fixo ou automático, repassado ao `rtl_tcp` | feito; usa o comando `set tuner gain by index` (0x0d) do rtl_tcp, visto funcionando na versão Blog do `rtl_tcp` (o nível sobe cerca de 20 dB do passo 0 ao 28 em 40 m) |
| ppm (`-c`) | repassado no início |
| Bias tee, vários clientes, uma FFT larga para a cascata | não feito |
| RTL-SDR Blog V4 real, de outra máquina da rede local (2026-12-22) | funciona: FM, 40 m, WWV 10 MHz (portadora em +8 Hz), 20 m; 256 kS/s estáveis com pausas de no máximo 90 ms |
| Rodando numa placa Linux ARM64, uso de CPU lá | não medido |

<a id="p2-8"></a>
## 2.8 Medições

Sinais de teste pelo caminho de 2.048 MS/s a 256 kS/s (3 estágios):

| O quê | Resultado |
|---|---|
| Tom dentro da banda de passagem (90 kHz) | 0,000 dB |
| Alias que entra desde 170 kHz | -84,5 dB |
| Alias que entra desde 600 kHz | -150 dB |
| Vizinha 20 dB mais forte, após sintonizar | -65 dB abaixo do sinal desejado (85 dB de rejeição) |
| Qualquer tamanho de bloco | saída idêntica |
| CPU, caminho completo, 2.048 MS/s de entrada | cerca de 1 % de um núcleo Apple-silicon; **não medido numa placa ARM** |

O servidor inteiro, com um cliente conectado, usou cerca de 1,5 % de um núcleo e 1,6 MB de memória nesse Mac.
São tons sintéticos, não sinais de antena.

<a id="p2-9"></a>
## 2.9 Compilar e testar

```
make                 # build/rtl_tcp_plus
sudo make install    # /usr/local/bin/rtl_tcp_plus (PREFIX=... para mudar)
make test            # testes unitários do filtro e do sintonizador
make bench           # custo de CPU do caminho do sinal
python3 tests/spy_test.py [taxa do dongle]   # a cadeia toda contra um rtl_tcp falso (precisa de python3 e numpy)
```

`tests/fake_rtl_tcp.py` é o dongle falso usado por esse teste. Licença: BSD de 3 cláusulas.
