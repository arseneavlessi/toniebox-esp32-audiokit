// ============================================================================
// Toniebox DIY - Carte NFC imprimable avec logement pour sticker + image collée
// ============================================================================
// Utilisation dans OpenSCAD :
//   part = "card"  -> Corps de la carte (face avant plane pour coller l'image)
//   part = "cover" -> Fin couvercle arrière clipsable (ferme le sticker NFC)
//
// Astuce : collez votre sticker NFC dans le logement arrière, clipsez/collez
// le petit couvercle arrière, et collez l'image imprimée (56 x 84 mm) devant !
// ============================================================================

part = "all"; // "all" | "card" | "cover"

$fn = 48;

// Dimensions extérieures de la carte
card_w = 60.0;
card_d = 88.0;
card_h = 3.0;
card_r = 5.0;

// Logement pour sticker NFC (rond Ø 25 mm ou Ø 30 mm)
tag_d = 31.0;        // Diamètre du logement (convient aux stickers 25-30 mm)
tag_h = 1.0;         // Profondeur pour le sticker
front_wall = 0.8;    // Épaisseur plastique côté image (lecture NFC parfaite)

// Couvercle arrière clipsable
cover_d = 35.0;
cover_h = 1.2;

// Cadre léger sur la face avant pour centrer l'image collée (optionnel)
image_frame_lip = 0.4; // Mettre 0 pour une face avant totalement lisse

module rounded_rect(w, d, h, r) {
  hull() {
    for (x = [-w/2 + r, w/2 - r], y = [-d/2 + r, d/2 - r]) {
      translate([x, y, 0]) cylinder(r = r, h = h);
    }
  }
}

module nfc_card_body() {
  difference() {
    union() {
      rounded_rect(card_w, card_d, card_h, card_r);
      if (image_frame_lip > 0) {
        translate([0, 0, card_h])
          difference() {
            rounded_rect(card_w, card_d, image_frame_lip, card_r);
            translate([0, 0, -0.1])
              rounded_rect(card_w - 4, card_d - 4, image_frame_lip + 0.5, max(1, card_r - 2));
          }
      }
    }

    // Cavité centrale pour le sticker NFC (côté dos Z = 0)
    translate([0, 0, card_h - front_wall - tag_h])
      cylinder(d = tag_d, h = tag_h + 0.1);

    // Feuillure pour le couvercle arrière
    translate([0, 0, -0.1])
      cylinder(d = cover_d + 0.3, h = cover_h + 0.1);

    // Petite encoche pour ouvrir/retirer le couvercle si besoin
    translate([0, cover_d/2, -0.1])
      cube([6, 3, cover_h + 0.2], center = true);
  }
}

module nfc_card_cover() {
  cylinder(d = cover_d, h = cover_h);
}

if (part == "all") {
  color("#f8fafc") nfc_card_body();
  color("#38bdf8") translate([card_w + 10, 0, 0]) nfc_card_cover();
} else if (part == "card") {
  nfc_card_body();
} else if (part == "cover") {
  nfc_card_cover();
}
