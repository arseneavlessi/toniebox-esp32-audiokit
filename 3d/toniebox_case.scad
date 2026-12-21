// ============================================================================
// Toniebox DIY - Boîtier propre & aligné (ESP32-Audio-Kit V2.2 + PN532 + 1 HP)
// ============================================================================
// Utilisation dans OpenSCAD :
//   part = "all"      -> Aperçu assemblé avec tous les composants en place
//   part = "exploded" -> Vue éclatée avec chaque composant à sa place
//   part = "base"     -> Boîtier principal (à imprimer à plat)
//   part = "lid"      -> Couvercle supérieur (retourné à plat pour impression)
//   part = "buttons"  -> 5 rallonges de boutons (à imprimer à plat)
// ============================================================================

part = "exploded"; // "all" | "exploded" | "base" | "lid" | "buttons"
explode = 38;      // Distance d'éclatement (mm) pour part = "exploded"

$fn = 48;

// --- Dimensions du boîtier (ajustées au PCB 82 x 73 mm pour accès direct aux ports) ---
wall = 3.0;          // Épaisseur des parois (mm)
pcb_w = 82.0;        // Largeur officielle Ai-Thinker ESP32-Audio-Kit V2.2
pcb_d = 73.0;        // Profondeur officielle Ai-Thinker ESP32-Audio-Kit V2.2
pcb_h_mount = 8.0;   // Hauteur des entretoises au fond

box_w = pcb_w + 2*wall + 2.0;  // 90 mm (1 mm de jeu de chaque côté du PCB)
box_d = 104.0;                 // 104 mm (laisse la place au HP devant + carte derrière)
box_h = 84.0;                  // 84 mm de hauteur totale
corner_r = 8.0;                // Coins arrondis sûrs pour enfants

// Position du PCB dans le boîtier (calé côté arrière Y+ pour aligner les boutons)
pcb_y = box_d/2 - wall - 1.0 - pcb_d/2; // +11.5 mm
pcb_z = wall + pcb_h_mount;             // 11.0 mm

// Entraxe des 4 trous M3 de l'ESP32-Audio-Kit V2.2
pcb_hole_dx = 74.0;
pcb_hole_dy = 65.0;

// --- Haut-parleur unique 4Ω 15W (centré en façade Y-) ---
spk_cut_d = 50.0;
spk_z = 42.0;

// --- Module PN532 rouge V3 (sous le couvercle supérieur) ---
pn532_w = 43.2;
pn532_d = 41.0;
pn532_top_skin = 1.2;

// --- Guide pour carte NFC sur le dessus (60 x 88 mm) ---
card_slot_w = 62.5;
card_slot_d = 90.5;
card_rim_h = 3.0;

// Positions X des 5 boutons utilisés (KEY1, KEY3, KEY4, KEY5, KEY6)
// Sur le PCB V2.2 : RST, BOOT, KEY1..KEY6 espacés de ~9.5 mm
btn_xs = [-19.0, 0.0, 9.5, 19.0, 28.5];

// ============================================================================
// MODULES UTILITAIRES
// ============================================================================
module rounded_box(w, d, h, r) {
  hull() {
    for (x = [-w/2 + r, w/2 - r], y = [-d/2 + r, d/2 - r]) {
      translate([x, y, 0]) cylinder(r = r, h = h);
    }
  }
}

module speaker_grille(diam) {
  for (x = [-diam/2 + 6 : 6 : diam/2 - 6]) {
    max_len = sqrt(max(1, (diam/2 - 3)^2 - x^2)) * 1.7;
    if (max_len > 6) {
      translate([x, 0, -1])
        hull() {
          translate([0, -max_len/2 + 1.5, 0]) cylinder(d = 2.8, h = wall + 4);
          translate([0,  max_len/2 - 1.5, 0]) cylinder(d = 2.8, h = wall + 4);
        }
    }
  }
}

// ============================================================================
// MAQUETTES 3D DES COMPOSANTS (alignées avec les découpes)
// ============================================================================
module mockup_esp32_audiokit() {
  // PCB noir ESP32-Audio-Kit V2.2 (82 x 73 x 1.6 mm)
  color("#111827") translate([0, 0, 0.8]) cube([pcb_w, pcb_d, 1.6], center = true);
  // Module ESP32-A1S (orienté vers Y- / l'avant)
  color("#9ca3af") translate([0, -14, 3.2]) cube([18, 25, 3.2], center = true);
  // Lecteur microSD (bord gauche X = -pcb_w/2)
  color("#d1d5db") translate([-pcb_w/2 + 7.5, -14, 2.8]) cube([15, 14, 2.5], center = true);
  // Port USB UART (bord gauche)
  color("#d1d5db") translate([-pcb_w/2 + 3, 2, 2.9]) cube([7, 8, 2.8], center = true);
  // Port USB POWER (bord gauche)
  color("#d1d5db") translate([-pcb_w/2 + 3, 16, 2.9]) cube([7, 8, 2.8], center = true);
  // Prise casque EARPHONES (bord droit X = +pcb_w/2)
  color("#374151") translate([pcb_w/2 - 5, -14, 4.0]) cube([12, 8, 5.0], center = true);
  // Boutons KEY1, KEY3, KEY4, KEY5, KEY6 (bord arrière Y = +pcb_d/2)
  for (bx = btn_xs) {
    color("#e5e7eb") translate([bx, pcb_d/2 - 3, 3.0]) cube([5, 5, 3.0], center = true);
  }
}

module mockup_speaker() {
  rotate([-90, 0, 0]) {
    color("#374151") cylinder(d1 = spk_cut_d + 4, d2 = 34, h = 14);
    color("#4b5563") translate([0, 0, 14]) cylinder(d = 32, h = 11);
  }
}

module mockup_pn532() {
  color("#dc2626") cube([pn532_w - 0.5, pn532_d - 0.5, 1.6], center = true);
  color("#1f2937") translate([0, 0, 1.2]) cube([7, 7, 1.0], center = true);
}

module mockup_nfc_card() {
  color("#f8fafc") rounded_box(60, 88, 3.0, 5.0);
  color("#fbbf24") translate([0, 0, 3.0]) rounded_box(55, 83, 0.3, 3.0);
}

// ============================================================================
// 1. BOÎTIER PRINCIPAL (BASE)
// ============================================================================
module case_base() {
  difference() {
    rounded_box(box_w, box_d, box_h - wall, corner_r);

    translate([0, 0, wall])
      rounded_box(box_w - 2*wall, box_d - 2*wall, box_h, max(2, corner_r - wall));

    // Grille du haut-parleur unique centré en façade (Y = -box_d/2)
    translate([0, -box_d/2 + wall + 0.5, spk_z])
      rotate([90, 0, 0])
        speaker_grille(spk_cut_d);

    // Découpes côté gauche alignées sur le PCB : microSD + USB UART + USB POWER
    translate([-box_w/2 + wall/2, pcb_y - 14, pcb_z + 3.0])
      cube([wall + 4, 17, 6], center = true); // MicroSD
    translate([-box_w/2 + wall/2, pcb_y + 2, pcb_z + 3.0])
      cube([wall + 4, 11, 7], center = true); // USB UART
    translate([-box_w/2 + wall/2, pcb_y + 16, pcb_z + 3.0])
      cube([wall + 4, 11, 7], center = true); // USB POWER

    // Découpe côté droit alignée sur EARPHONES
    translate([box_w/2 - wall/2, pcb_y - 14, pcb_z + 4.0])
      rotate([0, 90, 0])
        cylinder(d = 8.5, h = wall + 4, center = true);

    // 5 trous de boutons alignés sur KEY1, KEY3, KEY4, KEY5, KEY6 (face arrière)
    for (bx = btn_xs) {
      translate([bx, box_d/2 - wall/2, pcb_z + 3.0])
        rotate([90, 0, 0])
          cylinder(d = 6.6, h = wall + 4, center = true);
    }
  }

  // 4 colonnettes M3 aux coins pour fixer le couvercle
  for (x = [-box_w/2 + 6, box_w/2 - 6], y = [-box_d/2 + 6, box_d/2 - 6]) {
    difference() {
      translate([x, y, wall]) cylinder(d = 7.5, h = box_h - 2*wall);
      translate([x, y, box_h - 16]) cylinder(d = 2.6, h = 18);
    }
  }

  // 4 entretoises M3 alignées sous l'ESP32-Audio-Kit V2.2
  for (x = [-pcb_hole_dx/2, pcb_hole_dx/2], y = [pcb_y - pcb_hole_dy/2, pcb_y + pcb_hole_dy/2]) {
    difference() {
      translate([x, y, wall]) cylinder(d = 6.5, h = pcb_h_mount);
      translate([x, y, wall + 1]) cylinder(d = 2.5, h = pcb_h_mount);
    }
  }

  // Anneau de centrage interne du haut-parleur unique
  translate([0, -box_d/2 + wall, spk_z])
    rotate([-90, 0, 0])
      difference() {
        cylinder(d = spk_cut_d + 8, h = 4);
        translate([0, 0, -0.5]) cylinder(d = spk_cut_d, h = 5);
      }
}

// ============================================================================
// 2. COUVERCLE SUPÉRIEUR + SUPPORT PN532 + BERCEAU CARTE NFC
// ============================================================================
module case_lid() {
  difference() {
    union() {
      rounded_box(box_w, box_d, wall, corner_r);

      translate([0, 0, -3])
        difference() {
          rounded_box(box_w - 2*wall - 0.6, box_d - 2*wall - 0.6, 3, max(2, corner_r - wall));
          translate([0, 0, -0.5])
            rounded_box(box_w - 4*wall, box_d - 4*wall, 4, max(1, corner_r - 2*wall));
        }

      translate([0, 0, wall]) {
        difference() {
          rounded_box(card_slot_w + 6, card_slot_d + 6, card_rim_h, 6);
          translate([0, -4, -0.5])
            rounded_box(card_slot_w, card_slot_d + 4, card_rim_h + 1, 4);
        }
      }

      translate([0, 0, -7])
        difference() {
          cube([pn532_w + 6, pn532_d + 6, 7], center = true);
          translate([0, 0, -0.5])
            cube([pn532_w, pn532_d, 7.5], center = true);
        }
    }

    translate([-(pn532_w - 4)/2, -(pn532_d - 4)/2, -0.1])
      cube([pn532_w - 4, pn532_d - 4, wall - pn532_top_skin + 0.1]);

    for (x = [-box_w/2 + 6, box_w/2 - 6], y = [-box_d/2 + 6, box_d/2 - 6]) {
      translate([x, y, -1]) cylinder(d = 3.4, h = wall + 3);
      translate([x, y, wall - 1.5]) cylinder(d = 6.2, h = 2);
    }
  }
}

// ============================================================================
// 3. RALLONGES DE BOUTONS (x5, alignées sur btn_xs)
// ============================================================================
module button_caps() {
  for (bx = btn_xs) {
    translate([bx, 0, 0]) {
      cylinder(d = 7.8, h = 1.6);
      cylinder(d = 5.8, h = 7.0);
    }
  }
}

// ============================================================================
// ASSEMBLAGE / VUE ÉCLATÉE
// ============================================================================
module assembly(e = 0) {
  color("#1e293b", 0.9) case_base();

  translate([0, pcb_y, pcb_z + e * 0.6])
    mockup_esp32_audiokit();

  translate([0, -box_d/2 + wall + e * 0.4, spk_z + e * 0.2])
    mockup_speaker();

  translate([0, box_d/2 + 2 + e * 0.7, pcb_z + 3.0])
    rotate([90, 0, 0])
      color("#38bdf8") button_caps();

  translate([0, 0, box_h - wall - 3 + e * 1.2])
    mockup_pn532();

  color("#38bdf8", 0.75)
    translate([0, 0, box_h - wall + e * 2.0])
      case_lid();

  translate([0, 0, box_h + e * 3.0])
    mockup_nfc_card();
}

// ============================================================================
// RENDU SELON `part`
// ============================================================================
if (part == "all") {
  assembly(0);
} else if (part == "exploded") {
  assembly(explode);
} else if (part == "base") {
  case_base();
} else if (part == "lid") {
  rotate([180, 0, 0]) translate([0, 0, -wall]) case_lid();
} else if (part == "buttons") {
  button_caps();
}
