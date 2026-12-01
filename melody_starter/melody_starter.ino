// melody_starter — EECS 110, Week 8 lab. The team's song player. This tab joins the pieces; nobody edits it.
//
// THE ROLL FACTORY, AS A PROGRAM. Four pieces, one per teammate:
//
//   song.h         PIECE 1  Tier 1, the songs: each row a note and how many eighth notes it lasts
//   translate.ino  PIECE 2  Tier 2, the translator: a note number becomes hertz; eighth notes become milliseconds
//   play.ino       PIECE 3  Tier 3, the player: plays a song row by row, a gap after each note, stops at the end
//   changes.ino    PIECE 4  the lecture's changes, an octave up and twice as fast, written two ways
//
//   buttons.ino, screen.ino   STAFF. Reading the buttons and drawing the screen. Read them; don't edit them.
//
// HOW THIS TAB WORKS — read it top to bottom once before you start.
//   setup() runs once when the board starts: it wakes the screen, the speaker pin and the buttons.
//   loop() runs over and over, forever:
//     1. readButtons() says which button was just pressed: NEXT, PLAY, or NONE.
//     2. NEXT (D1, middle): move to the next choice. A choice is a song plus a version of it.
//     3. PLAY (D2, bottom): play the chosen song, with the chosen change applied to each row.
//   Version 3 is different on purpose: it EDITS the song before playing it. Try playing
//   "as written" again afterward, and listen.
//
// Speaker: pin 5 -> 100 ohm resistor -> speaker -> GND, as in Week 7.
// Board: Adafruit Feather ESP32-S3 Reverse TFT.  Library: Adafruit ST7735 and ST7789 Library.

#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <SPI.h>
#include "song.h"

#ifndef TFT_CS                 // the board package defines these; the fallbacks are this board's pins
  #define TFT_CS         7
  #define TFT_DC        39
  #define TFT_RST       40
  #define TFT_BACKLITE  45
  #define TFT_I2C_POWER 21
#endif

const int TEMPO_PIN = A0;
const int SPEAKER_PIN = 5;
const int NONE = 0;   // what readButtons() can say: nothing was pressed,
const int NEXT = 1;   // the next button was pressed,
const int PLAY = 2;   // or the play button was pressed
const int CUSTOM_MAX = 100;   // how many rows a song sent over USB may have
Note customSong[CUSTOM_MAX];
int customCount = 0;          // how many of those rows are actually filled in

// Turns a note name sent over USB ("C4", "F#4", "Bb3", "REST") into the note
// numbers used in song.h. Anything it cannot read comes back as REST.
int getPitch(const char* name) {
  if (name == NULL) {
    return REST;
  }
  if (strcmp(name, "REST") == 0 || strcmp(name, "R") == 0) {
    return REST;
  }

  int pitch;
  switch (name[0]) {
    case 'C': pitch = NOTE_C4; break;
    case 'D': pitch = NOTE_D4; break;
    case 'E': pitch = NOTE_E4; break;
    case 'F': pitch = NOTE_F4; break;
    case 'G': pitch = NOTE_G4; break;
    case 'A': pitch = NOTE_A4; break;
    case 'B': pitch = NOTE_B4; break;
    default:  return REST;
  }

  // NOTE_C4 is octave 4, so shift by whole octaves from there.
  int i = 1;
  if (name[i] == '#') {
    pitch = pitch + 1;
    i++;
  } else if (name[i] == 'b') {
    pitch = pitch - 1;
    i++;
  }
  if (name[i] < '0' || name[i] > '9') {
    return REST;
  }
  pitch = pitch + (name[i] - '4') * 12;
  return pitch;
}

const int VERSIONS = 6;
const char* VERSION_NAME[VERSIONS] = { "as written", "octave up", "twice as fast", "octave up, edited", "octave down", "octave down, edited" };

Adafruit_ST7789 tft = Adafruit_ST7789(TFT_CS, TFT_DC, TFT_RST);
int choice = 0;       // which song and version: song = choice / VERSIONS, version = choice % VERSIONS

void setup() {
  analogReadResolution(12);
#ifdef TFT_I2C_POWER
  pinMode(TFT_I2C_POWER, OUTPUT);
  digitalWrite(TFT_I2C_POWER, HIGH);
  delay(10);
#endif
#ifdef TFT_BACKLITE
  pinMode(TFT_BACKLITE, OUTPUT);
  digitalWrite(TFT_BACKLITE, HIGH);
#endif
  tft.init(135, 240);
  tft.setRotation(3);
  tft.setTextWrap(false);
  pinMode(SPEAKER_PIN, OUTPUT);
  setupButtons();
  showEverything(choice / VERSIONS, choice % VERSIONS);
  Serial.setRxBufferSize(1024);   // room for a whole song line, even while it plays
  Serial.begin(9600);
  Serial.println("Send a song as note/length pairs, e.g.: C4 2 D4 2 E4 4 REST 2");
}

void loop() {
  int pressed = readButtons();
  int s = choice / VERSIONS;          // which song
  int v = choice % VERSIONS;          // which version of it

  if (pressed == NEXT) {
    choice = choice + 1;
    if (choice >= SONG_COUNT * VERSIONS) {
      choice = 0;                     // past the last choice, back to the first
    }
    showEverything(choice / VERSIONS, choice % VERSIONS);
  }

  if (pressed == PLAY) {
    showEverything(s, v);
    if (v == 0) {
      playSong(SONGS[s], SONG_LENGTH[s], asWritten, s, v);    // PIECE 3, with PIECE 4's rules
    }
    if (v == 1) {
      playSong(SONGS[s], SONG_LENGTH[s], octaveUp, s, v);
    }
    if (v == 2) {
      playSong(SONGS[s], SONG_LENGTH[s], twiceAsFast, s, v);
    }
    if (v == 3) {
      octaveUpEverywhere(SONGS[s], SONG_LENGTH[s]);      // PIECE 4: edits the song itself
      playSong(SONGS[s], SONG_LENGTH[s], asWritten, s, v);
    }
    if (v == 4) {
      playSong(SONGS[s], SONG_LENGTH[s], octaveDown, s, v);
    }
    if (v == 5) {
      octaveDownEverywhere(SONGS[s], SONG_LENGTH[s]);      // PIECE 4: edits the song itself
      playSong(SONGS[s], SONG_LENGTH[s], asWritten, s, v);
    }
    showEverything(s, v);
  }
  if (Serial.available()) {
    String line = Serial.readStringUntil('\n');
    char buf[768];                       // ~100 notes of "C#4 2 "
    line.toCharArray(buf, sizeof buf);

    int n = 0;
    char* noteToken = strtok(buf, " \t\r");
    while (noteToken != NULL && n < CUSTOM_MAX) {
      char* durationToken = strtok(NULL, " \t\r");
      if (durationToken == NULL) {
        break;                           // a note with no length; stop here
      }
      int eighths = atoi(durationToken);
      if (eighths > 0) {
        customSong[n].pitch = getPitch(noteToken);
        customSong[n].eighths = eighths;
        n++;
      }
      noteToken = strtok(NULL, " \t\r");
    }

    if (n > 0) {
      customCount = n;
      SONGS[1] = customSong;             // slot 1 now plays the song you sent
      SONG_LENGTH[1] = customCount;
      SONG_NAME[1] = (char*)"Custom";
      SONG_DEFS[1].name = SONG_NAME[1];
      SONG_DEFS[1].notes = customSong;
      SONG_DEFS[1].length = customCount;

      Serial.print("Loaded ");
      Serial.print(customCount);
      Serial.println(" notes. Press D1 to reach it, D2 to play.");
      choice = 1 * VERSIONS;             // jump to the custom song, "as written"
      showEverything(1, 0);
    } else {
      Serial.println("No notes read; song unchanged.");
    }
  }
}
