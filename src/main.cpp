#include <Arduino.h>
#include <Servo.h>
#include <PS2X_lib.h>
#include <Wire.h>
#include "DFRobot_GestureFaceDetection.h"

// Manette PS2
PS2X ps2x;
#define PS2_DATA A0 //bleu
#define PS2_CMD A1 //vert
#define PS2_ATT A2 //rouge
#define PS2_CLK A3 //marron
//jaune gnd
//orange 3v

// Servomoteur
Servo Servo_dicretion;
const int pinServo_direction = 12;

Servo Servo_Z;
const int pinServo_Z = 11;

Servo Servo_angle;
const int pinServo_angle = 10;

Servo Servo_tire;
const int pinServo_tire = 9;

const int pinLaser = 8;
//g=>gnd
//v=>5v
//s=>signal

// Moteurs bas
const int M1 = 4;
const int E1   = 5;
const int E2   = 6;
const int M2 = 7;

//Moteur lanceur
const int pinMoteurLanceur = 3;

int currentSpeed = 0;
bool modeAutomatique = false;
bool ledAllumee = false;

int positionZ = 90;
int positionAngle = 90;

//capteur caméra
DFRobot_GestureFaceDetection_I2C gfd(0x72);
// D/T => SDA Vert
// C/R => SCL Bleu

// put function declarations here:
void gererMoteurs();
void gererDirection();
void gererZ();
void gererangle();
bool boutonPS2Appuye(uint8_t bouton);
void tirerNerf();
void gererLaser();
void automatique();

void setup() {
  // put your setup code here, to run once:
  Serial.begin(9600);
  delay(1000);

  // Servomoteur
  Servo_dicretion.attach(pinServo_direction);
  Servo_dicretion.write(90); // position du milieu par défaut

  Servo_Z.attach(pinServo_Z);
  Servo_Z.write(90);

  Servo_angle.attach(pinServo_angle);
  Servo_angle.write(90); // position du milieu par défaut

  Servo_tire.attach(pinServo_tire);
  Servo_tire.write(90);

  // Moteurs
  pinMode(E1, OUTPUT);
  pinMode(E2, OUTPUT);
  pinMode(M1, OUTPUT);
  pinMode(M2, OUTPUT);

  pinMode(pinMoteurLanceur, OUTPUT);

  pinMode(pinLaser, OUTPUT);
  digitalWrite(pinLaser, LOW);

  // Manette PS2
  // Paramètres : clock, command, attention, data, pressures, rumble
  int error = ps2x.config_gamepad(PS2_CLK, PS2_CMD, PS2_ATT, PS2_DATA, false, false);
  
  if (error == 0) {
    Serial.println("Connexion manette OK");
  } else {
    Serial.println("Problèmes connexion manette");
    // pour avoir plus de détails par erreur, regarder code à la fin de cet article :
    // www.hackster.io/igorF2/arduino-robot-with-ps2-controller-playstation-2-joystick-85bddc
  }

  delay(1000); // Laisse 1 seconde au récepteur PS2 pour se synchroniser
  ps2x.read_gamepad(false, false);

  // on démarre la communication I2C avec le capteur
  gfd.begin(&Wire);
  Serial.println("Capteur Gesture & Face pret !");

  delay(300);
  ps2x.read_gamepad(false, false);
}

void loop() {
  ps2x.read_gamepad(false, false);

  // Sécurité : si Haut et Bas sont détectés ensemble, c'est un bug de com PS2 -> on ignore
  if (ps2x.Button(PSB_PAD_UP) && ps2x.Button(PSB_PAD_DOWN)) {
    delay(20);
    return;
  }

  // Détection d'un nouvel appui sur Haut (PS2X a déjà une fonction pour ça)
  if (ps2x.ButtonPressed(PSB_PAD_UP)) {
    modeAutomatique = !modeAutomatique;
    Serial.print("Mode automatique: ");
    Serial.println(modeAutomatique ? "ON" : "OFF");

    // Si on vient d'entrer en mode auto, on coupe les moteurs et le laser une seule fois
    if (modeAutomatique) {
      analogWrite(E1, 0);
      analogWrite(E2, 0);
      digitalWrite(pinMoteurLanceur, LOW);
      Servo_tire.write(90);
      ledAllumee = false;
      digitalWrite(pinLaser, LOW);
    }
  }

  if (modeAutomatique) {
    automatique();
  } else {
    gererMoteurs();
    gererDirection();
    gererZ();
    gererangle();
    tirerNerf();
    gererLaser();
  }

  delay(20);
}


void gererMoteurs() {
  // Choix : axe y du joystick gauche pour avancer/reculer
  int joyY = ps2x.Analog(PSS_LY);
  
  // 128 environ -> position de repos (car 0 (haut) = avancer, et 255 (bas) = reculer donc milieu du joystick ~ 128)
  if (abs(joyY - 128) > 10) { // si on est pas en position de repos du coup
    if (joyY < 128) { // si on est vers le haut
      currentSpeed = map(joyY, 128, 0, 0, 255); // on change d'échelle, [128, 0] devient [0, 255] et on calcule joyY dans la nouvelle base
      digitalWrite(M1, HIGH);
      digitalWrite(M2, HIGH);
    } else { // si on est vers le bas du coup
      currentSpeed = map(joyY, 128, 255, 0, 255); // même principe
      digitalWrite(M1, LOW);
      digitalWrite(M2, LOW);
    }

    // On applique la vitesse sur les moteurs
    analogWrite(E1, currentSpeed);
    analogWrite(E2, currentSpeed);

  } else { // si on est en position de repos
    analogWrite(E1, 0);
    analogWrite(E2, 0);
  }
}

void gererDirection() {
  // Choix : axe x du joystick gauche pour la direction
  int joyX = ps2x.Analog(PSS_LX);

  if (abs(joyX - 128) > 15) { // zone morte
    int servoAngle = map(joyX, 0, 255, 45, 135); 
    Servo_dicretion.write(servoAngle);
  } else {
    Servo_dicretion.write(90); // position du milieu par défaut
  }
}

void gererZ() {
  // Le joystick droit déplace progressivement Z; le relâchement garde la position.
  static unsigned long dernierPas = 0;

  int joyX = ps2x.Analog(PSS_RX);
  int deviation = abs(joyX - 128);

  if (deviation <= 15) {
    return;
  }

  unsigned long intervalle = map(constrain(deviation, 16, 127), 16, 127, 140, 25);
  unsigned long maintenant = millis();
  if (maintenant - dernierPas < intervalle) {
    return;
  }

  dernierPas = maintenant;
  int direction = joyX < 128 ? 1 : -1;
  int nouvellePosition = constrain(positionZ + direction, 0, 180);
  if (nouvellePosition != positionZ) {
    positionZ = nouvellePosition;
    Servo_Z.write(positionZ);
  }
}

void gererangle() {
  // L'axe vertical commande progressivement l'angle; le relâchement garde la position.
  static unsigned long dernierPas = 0;

  int joyY = ps2x.Analog(PSS_RY);
  int deviation = abs(joyY - 128);

  if (deviation <= 30) {
    return;
  }

  unsigned long intervalle = map(constrain(deviation, 16, 127), 16, 127, 120, 20);
  unsigned long maintenant = millis();
  if (maintenant - dernierPas < intervalle) {
    return;
  }

  dernierPas = maintenant;
  int direction = joyY < 128 ? -1 : 1;
  int nouvellePosition = constrain(positionAngle + direction, 30, 135);
  if (nouvellePosition != positionAngle) {
    positionAngle = nouvellePosition;
    Servo_angle.write(positionAngle);
  }
}

void tirerNerf() {
  static bool boutonPrecedent = false;
  bool boutonAppuye = ps2x.Button(PSB_R2);

  if (boutonAppuye && !boutonPrecedent) {
    Serial.println("Nerf tirer");
    digitalWrite(pinMoteurLanceur, HIGH);
    delay(500); // temps pour que le moteur atteigne sa vitesse maximale
    Servo_tire.write(30);
    delay(1000); // durée du tir
    digitalWrite(pinMoteurLanceur, LOW);
    Servo_tire.write(90);
  } else if (!boutonAppuye && boutonPrecedent) {
    Servo_tire.write(90);
    digitalWrite(pinMoteurLanceur, LOW);
  }

  boutonPrecedent = boutonAppuye;
}

void gererLaser() {
  static bool boutonPrecedent = false;

  bool boutonActuel = ps2x.Button(PSB_CROSS);
  if (boutonActuel && !boutonPrecedent) {
    ledAllumee = !ledAllumee;
    digitalWrite(pinLaser, ledAllumee ? HIGH : LOW);
  }
  boutonPrecedent = boutonActuel;
}


void automatique() {
  static unsigned long derniereLecture = 0;
  static bool cibleActive = false;
  static int cibleX = 160;
  static int cibleY = 120;
  static unsigned long dernierVuCible = 0;

  if (millis() - derniereLecture < 200) {
    return;
  }
  derniereLecture = millis();

  uint16_t nombreVisages = gfd.getFaceNumber();
  uint16_t geste = gfd.getGestureType();
  uint16_t score = gfd.getGestureScore();
  int faceX = gfd.getFaceLocationX();
  int faceY = gfd.getFaceLocationY();

  // Aucun visage ou erreur : on relâche le verrouillage après 1 seconde
  if (nombreVisages == 0xFFFF || nombreVisages == 0) {
    if (millis() - dernierVuCible > 1000) {
      cibleActive = false;
    }
    return;
  }

  // --- RÉGLAGES DU SUIVI ---
  const int CENTRE_X = 160;   // Milieu de l'image (50 si échelle 0-100, ou 160 si 0-320)
  const int CENTRE_Y = 120;   // Milieu de l'image (50 si échelle 0-100, ou 120 si 0-240)
  const int ZONE_MORTE = 45;  // Tolérance autour du centre pour éviter que ça tremble
  const int PAS = 1;         // Vitesse de correction en degrés par étape
  const int SEUIL_SAUT = 50; // Au-delà de 50 px d'écart, on considère que c'est un autre visage

  // Calcul des distances par rapport au centre (sans racine carrée pour rester rapide)
  long distNouveauCentre = (long)(faceX - CENTRE_X) * (faceX - CENTRE_X) +
                           (long)(faceY - CENTRE_Y) * (faceY - CENTRE_Y);
  long distCibleCentre   = (long)(cibleX - CENTRE_X) * (cibleX - CENTRE_X) +
                           (long)(cibleY - CENTRE_Y) * (cibleY - CENTRE_Y);

  // --- GESTION DE LA PRIORITÉ SI PLUSIEURS VISAGES ---
  if (nombreVisages > 1 && cibleActive) {
    bool estAutreVisage = (abs(faceX - cibleX) > SEUIL_SAUT || abs(faceY - cibleY) > SEUIL_SAUT);

    if (estAutreVisage) {
      // Si l'autre visage est plus loin du centre et que notre cible était vue récemment, on l'ignore
      if (distNouveauCentre >= distCibleCentre && (millis() - dernierVuCible < 1000)) {
        Serial.println("Autre visage plus loin -> ignore");
        return;
      }
      Serial.println("Changement de cible : visage plus proche du centre !");
    }
  }

  // On valide et mémorise la cible actuelle
  cibleActive = true;
  cibleX = faceX;
  cibleY = faceY;
  dernierVuCible = millis();

  Serial.print("Visage X: ");
  Serial.print(faceX);
  Serial.print(" | Y: ");
  Serial.println(faceY);
  Serial.print("Visages: ");
  Serial.print(nombreVisages);
  Serial.print(" | Geste: ");
  Serial.print(geste);
  Serial.print(" | Score: ");
  Serial.println(score);
  
  int erreurX = faceX - CENTRE_X;
  int erreurY = faceY - CENTRE_Y;

  // Pilotage de l'axe X (Servo_Z)
  if (abs(erreurX) > ZONE_MORTE) {
    if (erreurX > 0) {
      positionZ += PAS; // Si le servo tourne du mauvais côté, change -= en +=
    } else {
      positionZ -= PAS; // et ici += en -=
    }
    positionZ = constrain(positionZ, 0, 180);
    Servo_Z.write(positionZ);
  }

  // Pilotage de l'axe Y (Servo_angle)
  if (abs(erreurY) > ZONE_MORTE) {
    if (erreurY > 0) {
      positionAngle += PAS; // Si le servo va dans le mauvais sens, inverse += et -=
    } else {
      positionAngle -= PAS;
    }
    positionAngle = constrain(positionAngle, 30, 135);
    Servo_angle.write(positionAngle);
  }

  if (geste == 4) {
    Serial.println("Nerf tirer");
    digitalWrite(pinMoteurLanceur, HIGH);
    delay(500);
    Servo_tire.write(30);
    delay(1000);
    digitalWrite(pinMoteurLanceur, LOW);
    Servo_tire.write(90);
  }
}
