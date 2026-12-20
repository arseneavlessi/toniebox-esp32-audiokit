// ============================================================================
// Toniebox DIY - Boîtier paramétrique pour ESP32-Audio-Kit V2.2 + PN532 + 2x HP
// ============================================================================
// Utilisation dans OpenSCAD :
//   1. Mesurez vos deux haut-parleurs 4Ω 15W (diamètre découpe + entraxe vis)
//   2. Changez `part` ci-dessous pour exporter chaque pièce en STL :
//      "all"     -> Aperçu assemblé
//      "base"    -> Boîtier principal (à imprimer à plat)
//      "lid"     -> Couvercle supérieur avec logement PN532 et guide-carte
//      "buttons" -> 5 rallonges de boutons (KEY1, KEY3, KEY4, KEY5, KEY6)
// ============================================================================

part = "all"; // "all" | "base" | "lid" | "buttons"

$fn = 48;

// --- Dimensions du boîtier ---
box_w = 176;         // Largeur totale (mm)
box_d = 108;         // Profondeur totale (mm)
box_h = 84;          // Hauteur totale (mm)
wall = 3.0;          // Épaisseur des parois (mm)
corner_r = 10;       // Rayon des coins arrondis (sûr pour enfants)

// --- Haut-parleurs 4Ω 15W (à ajuster selon vos mesures exactes) ---
spk_cut_d = 50;      // Diamètre du trou de découpe du haut-parleur
spk_screw_offset = 42; // Entraxe entre trous de vis (carré) ou 0 si collage
spk_z = 38;          // Hauteur du centre des HP depuis le bas
spk_x_offset = 48;   // Écartement depuis le centre (gauche/droite)

// --- Carte ESP32-Audio-Kit V2.2 ---
pcb_w = 82.0;
pcb_d = 73.0;
pcb_hole_dx = 74.0;  // Entraxe approximatif des 4 trous de fixation M3
pcb_hole_dy = 65.0;

// --- Module PN532 rouge V3 (sous le couvercle supérieur) ---
pn532_w = 43.2;
pn532_d = 41.0;
pn532_top_skin = 1.2; // Épaisseur plastique au-dessus du PN532 (lecture optimale)

// --- Guide pour carte NFC sur le dessus ---
card_slot_w = 62.5;   // Largeur carte (60 mm) + jeu
card_slot_d = 90.5;   // Hauteur carte (88 mm) + jeu
card_rim_h = 3.0;     // Rebord de maintien de la carte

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
  // Grille sûre pour enfants (fentes verticales arrondies)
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
// 1. BOÎTIER PRINCIPAL (BASE)
// ============================================================================
module case_base() {
  difference() {
    // Coque extérieure
    rounded_box(box_w, box_d, box_h - wall, corner_r);

    // Cavité intérieure
    translate([0, 0, wall])
      rounded_box(box_w - 2*wall, box_d - 2*wall, box_h, max(2, corner_r - wall));

    // Grilles des 2 haut-parleurs en façade (face avant Y = -box_d/2)
    for (sx = [-spk_x_offset, spk_x_offset]) {
      translate([sx, -box_d/2 + wall + 0.5, spk_z])
        rotate([90, 0, 0])
          speaker_grille(spk_cut_d);
    }

    // Accès arrière / latéral pour ESP32-Audio-Kit (centré à l'arrière)
    // Port USB Power/UART + MicroSD (côté gauche du PCB)
    translate([-pcb_w/2 - 8, 12, 16])
      cube([20, 44, 18], center = true);

    // Prise casque EARPHONES (côté droit du PCB -> accessible sur le côté droit)
    translate([box_w/2 - wall/2, 16, 18])
      rotate([0, 90, 0])
        cylinder(d = 9, h = wall + 4, center = true);

    // 5 trous pour rallonges de boutons en façade basse (ou à l'arrière)
    for (i = [0:4]) {
      translate([-28 + i*14, box_d/2 - wall/2, 18])
        rotate([90, 0, 0])
          cylinder(d = 7.2, h = wall + 4, center = true);
    }
  }

  // 4 colonnettes M3 pour fixer le couvercle aux coins
  for (x = [-box_w/2 + 8, box_w/2 - 8], y = [-box_d/2 + 8, box_d/2 - 8]) {
    difference() {
      translate([x, y, wall])
        cylinder(d = 8, h = box_h - 2*wall);
      translate([x, y, box_h - 16])
        cylinder(d = 2.6, h = 18); // Pour vis M3 autotaraudeuse
    }
  }

  // 4 entretoises pour l'ESP32-Audio-Kit V2.2 au fond
  for (x = [-pcb_hole_dx/2, pcb_hole_dx/2], y = [-pcb_hole_dy/2 + 6, pcb_hole_dy/2 + 6]) {
    difference() {
      translate([x, y, wall])
        cylinder(d = 7, h = 8);
      translate([x, y, wall + 1])
        cylinder(d = 2.6, h = 8);
    }
  }

  // Anneaux de centrage/fixation interne des 2 haut-parleurs
  for (sx = [-spk_x_offset, spk_x_offset]) {
    translate([sx, -box_d/2 + wall, spk_z])
      rotate([-90, 0, 0])
        difference() {
          cylinder(d = spk_cut_d + 8, h = 4);
          translate([0, 0, -0.5]) cylinder(d = spk_cut_d, h = 5);
        }
  }
}

// ============================================================================
// 2. COUVERCLE SUPÉRIEUR + SUPPORT PN532 + BERCEAU CARTE NFC
// ============================================================================
module case_lid() {
  difference() {
    union() {
      // Plaque principale du couvercle
      rounded_box(box_w, box_d, wall, corner_r);

      // Lèvre d'emboîtement intérieure
      translate([0, 0, -3])
        difference() {
          rounded_box(box_w - 2*wall - 0.6, box_d - 2*wall - 0.6, 3, max(2, corner_r - wall));
          translate([0, 0, -0.5])
            rounded_box(box_w - 4*wall, box_d - 4*wall, 4, max(1, corner_r - 2*wall));
        }

      // Berceau / guide en U sur le dessus pour poser la carte NFC
      translate([0, 0, wall]) {
        // Bord gauche, droite et arrière (avant ouvert pour glisser/retirer la carte)
        difference() {
          rounded_box(card_slot_w + 6, card_slot_d + 6, card_rim_h, 6);
          translate([0, -4, -0.5])
            rounded_box(card_slot_w, card_slot_d + 4, card_rim_h + 1, 4);
        }
      }

      // Berceau de maintien du PN532 sous le couvercle
      translate([0, 0, -7])
        difference() {
          cube([pn532_w + 6, pn532_d + 6, 7], center = true);
          translate([0, 0, -0.5])
            cube([pn532_w, pn532_d, 7.5], center = true);
        }
    }

    // Amincissement au-dessus de l'antenne du PN532 (pour lecture NFC à 100%)
    translate([-(pn532_w - 4)/2, -(pn532_d - 4)/2, -0.1])
      cube([pn532_w - 4, pn532_d - 4, wall - pn532_top_skin + 0.1]);

    // 4 trous de vis M3 pour fermer le couvercle
    for (x = [-box_w/2 + 8, box_w/2 - 8], y = [-box_d/2 + 8, box_d/2 - 8]) {
      translate([x, y, -1]) cylinder(d = 3.4, h = wall + 3);
      translate([x, y, wall - 1.5]) cylinder(d = 6.2, h = 2); // Tête fraisée/noyée
    }
  }
}

// ============================================================================
// 3. RALLONGES DE BOUTONS (x5)
// ============================================================================
module button_caps() {
  for (i = [0:4]) {
    translate([-28 + i*14, 0, 0]) {
      cylinder(d = 9.0, h = 2);
      cylinder(d = 6.4, h = 10);
    }
  }
}

// ============================================================================
// RENDU SELON `part`
// ============================================================================
if (part == "all") {
  color("#1e293b") case_base();
  color("#38bdf8", 0.85) translate([0, 0, box_h - wall]) case_lid();
} else if (part == "base") {
  case_base();
} else if (part == "lid") {
  // Retourné à plat pour impression sans supports
  rotate([180, 0, 0]) translate([0, 0, -wall]) case_lid();
} else if (part == "buttons") {
  button_caps();
}
