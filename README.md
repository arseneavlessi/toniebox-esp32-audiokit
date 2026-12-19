# Toniebox DIY — ESP32-Audio-Kit V2.2 (AC101) + PN532

Lecteur audio sans écran façon **Toniebox** basé sur l'**Ai-Thinker ESP32-Audio-Kit V2.2 (rev 2957, codec AC101)**, un lecteur NFC **PN532 (I2C)** et une carte **microSD**.

## Fonctionnalités
* **Lecture automatique NFC** dès qu'on pose une figurine / un sticker sur le lecteur PN532 (cœur 0 dédié au PN532 pour un son 100 % fluide sur le cœur 1).
* **Reprise exacte de la lecture** à la position où la figurine a été retirée (`lastIdx` + `lastPos` sauvegardés en NVS et sur `/tonies.json`).
* **Arrêt en fin d'histoire** (attend qu'on retire et repose la figurine ou qu'on appuie sur *Recommencer à 0*).
* **Interface Web complète** (`http://toniebox.local` ou `http://192.168.4.1` en mode AP `Toniebox-AP` avec portail captif) :
  * Explorateur de carte SD cliquable (dossiers & fichiers audio, lecture directe, suppression)
  * Envoi de fichiers `.mp3` / `.wav` / `.m4a` / `.aac` / `.flac` / `.ogg` directement depuis le téléphone avec barre de progression
  * Association des tags NFC à un dossier SD, un fichier unique ou une Webradio
  * Contrôle lecture, pause, piste suivante/précédente, *Recommencer à 0*, volume (0–21), arrêt au retrait, et *Bip Test* 440 Hz
  * Import de la configuration Wi-Fi par **image QR Code** (décodage 100 % hors-ligne via `jsQR`) ou texte `WIFI:T:WPA;S:...;P:...;;`
* **Boutons physiques sur la carte :**
  * `KEY1` (`GPIO 36`) : Recommencer à 0
  * `KEY3` (`GPIO 19`) : Play / Pause
  * `KEY4` (`GPIO 23`) : Piste suivante
  * `KEY5` (`GPIO 18`) : Volume `-`
  * `KEY6` (`GPIO 5`) : Volume `+`

## Matériel & Réglages

### 1. Switchs DIP de l'ESP32-Audio-Kit V2.2
* **Switch 1** (`IO13-KEY2`) : **OFF**
* **Switch 2** (`IO13-DATA3`) : **OFF**
* **Switch 3** (`IO15-CMD`) : **ON** (active le lecteur microSD en mode 1-bit)
* **Switch 4** (`IO13-MTCK`) : **ON** (libère `GPIO 13` sur le connecteur `JTAG`)
* **Switch 5** (`IO15-MTDO`) : **OFF**

### 2. Switchs du module PN532
* Mode **I2C** : **`1 = ON`, `2 = OFF`**

### 3. Câblage PN532 → ESP32-Audio-Kit V2.2
| PN532 | ESP32-Audio-Kit V2.2 |
| :--- | :--- |
| **GND** | `GND` |
| **VCC** | `3V3` |
| **SDA** | `MTCK` (`GPIO 13` sur le connecteur `JTAG` en haut à gauche) |
| **SCL** | `IO22` (connecteur 2×7 en haut à droite) |

### 4. Audio & Carte SD
* **Codec AC101** : `I2C` sur `SDA=33, SCL=32` (`0x1A`), `I2S` sur `MCLK=0, BCLK=27, LRC=26, DOUT=25`, `PA_EN=21`.
* **Haut-parleurs** : 1 HP `4 Ω` (3–15 W) sur `LOUT`, 1 HP `4 Ω` sur `ROUT`, ou casque sur `EARPHONES`.
* **Carte microSD** : formatée en **FAT32 (MBR)**.

## Compilation & Flash (PlatformIO)
```bash
pio run -t upload
```
