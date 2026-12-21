// ============================================================================
// Toniebox DIY - Boîtier compact (1 HP) + Vue éclatée + Composants 3D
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

// --- Dimensions du boîtier (compact 1 haut-parleur) ---
box_w = 114;         // Largeur totale (mm)
box_d = 108;         // Profondeur totale (mm)
box_h = 84;          // Hauteur totale (mm)
wall = 3.0;          // Épaisseur des parois (mm)
corner_r = 10;       // Rayon des coins arrondis (sûr pour enfants)

// --- Haut-parleur unique 4Ω 15W ---
spk_cut_d = 50;      // Diamètre du trou de découpe du haut-parleur
spk_z = 38;          // Hauteur du centre du HP depuis le bas
spk_x_offset = 0;    // Centré en façade

// --- Carte ESP32-Audio-Kit V2.2 ---
pcb_w = 82.0;
pcb_d = 73.0;
pcb_hole_dx = 74.0;
pcb_hole_dy = 65.0;

// --- Module PN532 rouge V3 (sous le couvercle supérieur) ---
pn532_w = 43.2;
pn532_d = 41.0;
pn532_top_skin = 1.2;

// --- Guide pour carte NFC sur le dessus ---
card_slot_w = 62.5;
card_slot_d = 90.5;
card_rim_h = 3.0;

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
// MAQUETTES 3D DES COMPOSANTS (pour vérification d'assemblage / vue éclatée)
// ============================================================================
module mockup_esp32_audiokit() {
  // PCB noir ESP32-Audio-Kit V2.2
  color("#111827") cube([pcb_w, pcb_d, 1.6], center = true);
  // Module métallique ESP32-A1S
  color("#9ca3af") translate([0, 12, 2.5]) cube([18, 25, 3.2], center = true);
  // Lecteur microSD (côté gauche)
  color("#d1d5db") translate([-pcb_w/2 + 8, 10, 2.2]) cube([15, 14, 2.5], center = true);
  // Ports micro-USB (côté gauche)
  color("#d1d5db") translate([-pcb_w/2 + 2, -6, 2.2]) cube([7, 8, 2.8], center = true);
  color("#d1d5db") translate([-pcb_w/2 + 2, -20, 2.2]) cube([7, 8, 2.8], center = true);
  // Prise casque EARPHONES (côté droit)
  color("#374151") translate([pcb_w/2 - 4, 16, 3.5]) cube([12, 8, 5], center = true);
  // 5 boutons tactiles
  for (i = [0:4]) {
    color("#e5e7eb") translate([-28 + i*14, -pcb_d/2 + 4, 2.5]) cube([5, 5, 3], center = true);
  }
}

module mockup_speaker() {
  rotate([-90, 0, 0]) {
    // Saladier / cône
    color("#374151") cylinder(d1 = spk_cut_d + 4, d2 = 34, h = 14);
    // Aimant arrière
    color("#4b5563") translate([0, 0, 14]) cylinder(d = 32, h = 12);
  }
}

module mockup_pn532() {
  color("#dc2626") cube([pn532_w - 0.5, pn532_d - 0.5, 1.6], center = true);
  color("#1f2937") translate([0, 0, 1.2]) cube([7, 7, 1.0], center = true);
}

module mockup_nfc_card() {
  color("#f8fafc") rounded_box(60, 88, 3.0, 5.0);
  color("#fbbf24") translate([0, 0, 3.0]) rounded_box(55, 83, 0.3, 3.0); // Image collée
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
    translate([spk_x_offset, -box_d/2 + wall + 0.5, spk_z])
      rotate([90, 0, 0])
        speaker_grille(spk_cut_d);

    // Accès USB Power/UART + MicroSD (côté gauche)
    translate([-box_w/2 + wall/2, 6, 16])
      cube([wall + 4, 44, 18], center = true);

    // Prise casque EARPHONES (côté droit)
    translate([box_w/2 - wall/2, 22, 16])
      rotate([0, 90, 0])
        cylinder(d = 9, h = wall + 4, center = true);

    // 5 trous pour rallonges de boutons (face arrière Y = +box_d/2)
    for (i = [0:4]) {
      translate([-28 + i*14, box_d/2 - wall/2, 16])
        rotate([90, 0, 0])
          cylinder(d = 7.2, h = wall + 4, center = true);
    }
  }

  // 4 colonnettes M3 pour fixer le couvercle
  for (x = [-box_w/2 + 8, box_w/2 - 8], y = [-box_d/2 + 8, box_d/2 - 8]) {
    difference() {
      translate([x, y, wall]) cylinder(d = 8, h = box_h - 2*wall);
      translate([x, y, box_h - 16]) cylinder(d = 2.6, h = 18);
    }
  }

  // 4 entretoises pour l'ESP32-Audio-Kit V2.2 au fond
  for (x = [-pcb_hole_dx/2, pcb_hole_dx/2], y = [-pcb_hole_dy/2 + 6, pcb_hole_dy/2 + 6]) {
    difference() {
      translate([x, y, wall]) cylinder(d = 7, h = 8);
      translate([x, y, wall + 1]) cylinder(d = 2.6, h = 8);
    }
  }

  // Anneau de centrage/fixation interne du haut-parleur unique
  translate([spk_x_offset, -box_d/2 + wall, spk_z])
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

    for (x = [-box_w/2 + 8, box_w/2 - 8], y = [-box_d/2 + 8, box_d/2 - 8]) {
      translate([x, y, -1]) cylinder(d = 3.4, h = wall + 3);
      translate([x, y, wall - 1.5]) cylinder(d = 6.2, h = 2);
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
// ASSEMBLAGE / VUE ÉCLATÉE
// ============================================================================
module assembly(e = 0) {
  // 1. Base du boîtier
  color("#1e293b", 0.9) case_base();

  // 2. Carte ESP32-Audio-Kit V2.2 sur ses entretoises
  translate([0, 6, wall + 8.8 + e * 0.6])
    mockup_esp32_audiokit();

  // 3. Haut-parleur 4Ω 15W en façade (sort vers l'arrière en vue éclatée)
  translate([spk_x_offset, -box_d/2 + wall + e * 0.4, spk_z + e * 0.2])
    mockup_speaker();

  // 4. 5 rallonges de boutons à l'arrière
  translate([0, box_d/2 + 2 + e * 0.7, 16])
    rotate([90, 0, 0])
      color("#38bdf8") button_caps();

  // 5. Module PN532 rouge sous le couvercle
  translate([0, 0, box_h - wall - 3 + e * 1.2])
    mockup_pn532();

  // 6. Couvercle supérieur
  color("#38bdf8", 0.75)
    translate([0, 0, box_h - wall + e * 2.0])
      case_lid();

  // 7. Carte NFC avec image posée dessus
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
