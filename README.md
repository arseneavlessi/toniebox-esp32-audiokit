# Toniebox DIY — ESP32-Audio-Kit V2.2 (AC101) + PN532

Lecteur audio sans écran façon **Toniebox** basé sur l'**Ai-Thinker ESP32-Audio-Kit V2.2 (rev 2957, codec AC101)**, un lecteur NFC **PN532 (I2C)** et une carte **microSD**.

---

## Fonctionnalités
* **Lecture automatique NFC** dès qu'on pose une figurine / un sticker sur le lecteur PN532 (cœur 0 dédié au PN532 pour un son 100 % fluide sur le cœur 1).
* **Reprise exacte de la lecture** à la position où la figurine a été retirée (`lastIdx` + `lastPos` sauvegardés en NVS et sur `/tonies.json`).
* **Coupure rapide au retrait** (~0,35 s) lorsque l'option *"Stopper la lecture quand on retire la figurine"* est activée.
* **Arrêt en fin d'histoire** : à la fin du dossier, la lecture s'arrête et attend qu'on retire puis repose la figurine (ou qu'on appuie sur *Recommencer à 0*).
* **Interface Web complète** (`http://toniebox.local` ou `http://192.168.4.1` en mode AP) :
  * Explorateur de carte SD cliquable (dossiers & fichiers audio, lecture directe, suppression)
  * Envoi de fichiers `.mp3` / `.wav` / `.m4a` / `.aac` / `.flac` / `.ogg` directement depuis le téléphone avec barre de progression en `%`
  * Association des tags NFC à un dossier SD, un fichier unique ou une Webradio
  * Contrôles : Play/Pause, Précédent/Suivant, Stop, *Recommencer à 0*, Volume (0–21), *Bip Test* 440 Hz
  * Import de la configuration Wi-Fi par **image QR Code** (décodage 100 % hors-ligne via `jsQR`) ou texte `WIFI:T:WPA;S:...;P:...;;`

---

## Guide d'utilisation pas à pas

### 1. Préparer la carte microSD
* Formatez la carte microSD en **FAT32** avec table de partition **MBR**.
* Insérez-la dans le lecteur de l'ESP32-Audio-Kit (avec le **switch 3 sur ON**).

### 2. Premier démarrage & Configuration du Wi-Fi
1. Au premier démarrage, la Toniebox crée un réseau Wi-Fi nommé **`Toniebox-AP`** (sans mot de passe).
2. Connectez votre téléphone à **`Toniebox-AP`**.
   * *Astuce téléphone :* si le navigateur ne charge pas la page parce que le téléphone bascule en 4G/5G, activez le **Mode Avion** puis réactivez uniquement le **Wi-Fi** (`Toniebox-AP`).
   * Ouvrez **`http://192.168.4.1`** directement dans **Safari** ou **Chrome** (évitez la fenêtre pop-up Wi-Fi automatique qui bloque la sélection de fichiers).
3. En bas de la page, dans **Paramètres & Wi-Fi** :
   * **Avec un QR Code Wi-Fi :** cliquez sur **"Choisir une image de QR Code Wi-Fi"** et sélectionnez une photo/capture d'écran du QR Code de votre box internet (ou collez le texte `WIFI:T:WPA;S:...;P:...;;`). Le nom du Wi-Fi et le mot de passe se remplissent automatiquement.
   * **Ou manuellement :** saisissez le nom (SSID) et le mot de passe de votre Wi-Fi.
4. Cliquez sur **Enregistrer Wi-Fi et redémarrer**.
5. Une fois connectée à votre box, l'interface est accessible à tout moment sur **`http://toniebox.local`** (ou sur l'IP locale affichée dans le moniteur série).

### 3. Envoyer des fichiers audio depuis le téléphone
1. Dans la section **Envoyer des fichiers audio**, indiquez un nom de dossier (ex. `/petit_prince`).
2. Sélectionnez un ou plusieurs fichiers `.mp3` / `.wav` / `.m4a` sur votre téléphone.
3. Cliquez sur **Envoyer sur la carte SD** et attendez la fin de la barre de progression (`100 %` / `✅`).
   * *Note :* l'ESP32 ne peut pas lire directement un lien YouTube ; convertissez l'audio en `.mp3` puis envoyez-le via cette section, ou utilisez une URL directe de Webradio/MP3.

### 4. Associer et utiliser une figurine / un sticker NFC
1. Posez la figurine ou le sticker NFC sur le **PN532** : son code `UID` apparaît automatiquement dans **UID du Tag**.
2. Donnez-lui un nom (ex. `Le Petit Prince`).
3. Dans l'**Explorateur carte SD**, cliquez sur un dossier (ex. `📁 petit_prince`) puis sur **Choisir ce dossier** (ou cliquez sur un fichier `🎵` pour un fichier unique).
4. Cliquez sur **Enregistrer la figurine**.
5. Dès que vous posez la figurine sur la boîte, la lecture démarre automatiquement !

### 5. Boutons physiques sur la carte
* `KEY1` (`GPIO 36`) : **Recommencer à 0**
* `KEY3` (`GPIO 19`) : **Play / Pause**
* `KEY4` (`GPIO 23`) : **Piste suivante**
* `KEY5` (`GPIO 18`) : **Volume `-`**
* `KEY6` (`GPIO 5`) : **Volume `+`**

---

## Matériel & Câblage

### 1. Switchs DIP de l'ESP32-Audio-Kit V2.2 (rev 2957)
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

### 4. Audio & Alimentation
* **Codec AC101** : `I2C` sur `SDA=33, SCL=32` (`0x1A`), `I2S` sur `MCLK=0, BCLK=27, LRC=26, DOUT=25`, `PA_EN=21`.
* **Haut-parleurs** : 1 HP `4 Ω` (3–15 W) sur `LOUT`, 1 HP `4 Ω` sur `ROUT`, ou casque sur `EARPHONES`.
* **Alimentation recommandée :** `5 V / 2 A` sur le port USB (ou batterie adaptée) si deux haut-parleurs 4 Ω sont utilisés à fort volume.

---

## Compilation & Flash (PlatformIO)
```bash
pio run -t upload
```
