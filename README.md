
# Not Not Game
An Embedded Systems project implemented on the **ATmega32** microcontroller using **AVR-GCC** and simulated in **Proteus**.

## Overview

Not Not Game is a fast-paced reaction game inspired by the mobile game *Not Not*. Players must interpret logical instructions and quickly press the correct direction key before the timer expires.

The project supports both **Single Player** and **Two Player** modes, includes dynamic difficulty adjustment, EEPROM leaderboard storage, LCD interface, buzzer feedback, LED countdown visualization, and UART communication.

---

# Features

## Single Player

- 3-letter player name entry
- Dynamic game difficulty
- Combo scoring (+2 points)
- EEPROM Top-5 leaderboard
- Timer-based gameplay
- Game ends after first mistake or timeout


- puzzle 
![single](images/game.png)
leaderboard
![leaderboard](images/leaderboard.png)
---

## Two Player

- Player 1 controls:
  - W = Up
  - A = Left
  - S = Down
  - D = Right

- Player 2 controls:
  - I = Up
  - J = Left
  - K = Down
  - L = Right

Rules:

- First player reaching **15 points wins**
- Correct answer:
  - +1 point
  - +2 points if answered within 1000 ms (Combo)
- Wrong answer:
  - −1 point (minimum score is 0)
- Difficulty depends on:

```
Total Score = ScoreP1 + ScoreP2
```
- 2 player game
![two](images/game2.png)
- player 2 wins after 15 points
![win](images/p2win.png)

---

# Puzzle Types

The game contains 9 puzzle types.

| Puzzle | Description |
|---------|-------------|
| GO | Press the shown direction |
| NOT | Press any direction except the shown one |
| NOT NOT | Press the shown direction |
| NOT³ | Triple negation |
| NOTHING | Do not press anything |
| NOT NOTHING | Press any valid direction |
| NOT D1 AND D2 | Logical AND puzzle |
| NOT D1 OR D2 | Logical OR puzzle |
| REV | Press the opposite direction |

---

# Difficulty Levels

## Easy (Score 0–2)

Puzzles:

- GO
- NOT
- NOT NOT

---

## Medium (Score 3–6)

Puzzles:

- NOT³
- NOTHING
- NOT NOTHING
- Random puzzle from Easy

Timer:

```
2/3 × Normal Time
```

---

## Hard (Score ≥7)

First introduction:

- AND
- OR
- REV

After that:

- Random selection from all 9 puzzle types

Timer:

```
Normal Time / 2
Minimum = 300 ms
```

---

# Combo System

If a player answers within

```
< 1000 ms
```

they receive

```
+2 points
```

instead of

```
+1 point
```

---

# Hardware

- ATmega32
- 16×2 LCD
- Potentiometer
- LED Bar Graph
- Green LED
- Buzzer / Sounder
- UART Virtual Terminal
- EEPROM
- ADC
- Timer1

---

# EEPROM Leaderboard

Single Player mode stores the Top 5 players.

Each record contains

- 3-letter player name
- Score

EEPROM is accessed using manually implemented read/write functions without using

```cpp
<avr/eeprom.h>
```

Leaderboard is preserved after power loss.

---

# Timer

Timer1 operates in CTC mode.

Responsibilities:

- Countdown timer
- LED bar update
- Buzzer warning
- Time expiration detection

---

# UART Interface

UART is used for

- Mode selection
- Player name entry
- Puzzle debugging
- Winner announcement
- Leaderboard display

Baud Rate:

```
9600
```

---

# LCD Interface

The LCD displays

- Current puzzle
- Remaining time
- Difficulty
- Scores
- Winner
- Game Over messages

---

# Proteus Components

- ATMEGA32
- LM016L LCD
- POT-HG
- LED-BARGRAPH-GRN
- LED-GREEN
- SOUNDER / BUZZER
- RESPACK-8
- Virtual Terminal


