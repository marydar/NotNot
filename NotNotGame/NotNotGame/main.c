#define F_CPU 8000000UL
#define DEBUG_FORCE_PUZZLE 1

#define DEBUG_TYPE PUZZLE_NOT
#define DEBUG_DIR  DIR_LEFT

#include <avr/io.h>
#include <util/delay.h>
#include <avr/interrupt.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

//LCD 4-Bit
#define LCD_PRT PORTB
#define LCD_DDR DDRB
#define LCD_PIN PINB
#define LCD_RS 0
#define LCD_EN 1

//Buzzer
#define BUZZER_PIN PA1
#define BUZZER_PORT PORTA
#define BUZZER_DDR DDRA


volatile uint32_t total_time_ms = 0;
volatile uint32_t remaining_time_ms = 0;
volatile uint32_t current_round_time_ms = 0;
volatile uint8_t timer_running = 1;
volatile uint16_t total_time = 0;
volatile int16_t current_time = 0;
volatile uint8_t led_pattern = 0xFF;

uint16_t score_p1 = 0;
uint16_t score_p2 = 0;

uint16_t total_score = 0;

uint16_t puzzleCounter = 0;



void lcd_latch() {
	LCD_PRT |= (1 << LCD_EN); _delay_us(1);
	LCD_PRT &= ~(1 << LCD_EN); _delay_us(100);
}

void lcd_command(unsigned char cmd) {
	LCD_PRT = (LCD_PRT & 0x0F) | (cmd & 0xF0);
	LCD_PRT &= ~(1 << LCD_RS);
	lcd_latch();
	LCD_PRT = (LCD_PRT & 0x0F) | (cmd << 4);
	lcd_latch();
	_delay_ms(2);
}

void lcd_char(unsigned char data) {
	LCD_PRT = (LCD_PRT & 0x0F) | (data & 0xF0);
	LCD_PRT |= (1 << LCD_RS);
	lcd_latch();
	LCD_PRT = (LCD_PRT & 0x0F) | (data << 4);
	lcd_latch();
	_delay_ms(2);
}

void lcd_init() {
	LCD_DDR = 0xFF; _delay_ms(20);
	LCD_PRT &= ~(1 << LCD_EN);
	lcd_command(0x33); lcd_command(0x32); lcd_command(0x28);
	lcd_command(0x0C); // Display ON, Cursor OFF
	lcd_command(0x01); _delay_ms(2);
	lcd_command(0x06);
}

void lcd_print(const char *str) {
	for (int i = 0; str[i] != 0; i++) lcd_char(str[i]);
}

void lcd_gotoxy(unsigned char x, unsigned char y) {
	unsigned char firstCharAdr[] = {0x80, 0xC0};
	lcd_command(firstCharAdr[y] + x);
}

void lcd_clear() {
	lcd_command(0x01);
	_delay_ms(2);
}

//UART
void uart_init(uint16_t baud) {
	uint16_t ubrr = F_CPU / 16 / baud - 1;
	UBRRH = (uint8_t)(ubrr >> 8);
	UBRRL = (uint8_t)ubrr;
	UCSRB = (1 << RXEN) | (1 << TXEN);
	UCSRC = (1 << URSEL) | (1 << UCSZ1) | (1 << UCSZ0);
}

void uart_transmit(char data) {
	while (!(UCSRA & (1 << UDRE)));
	UDR = data;
}

void uart_print(const char* str) {
	while (*str) uart_transmit(*str++);
}

char uart_receive_blocking() {
	while (!(UCSRA & (1 << RXC)));
	return UDR;
}

char uart_receive_nonblocking() {
	if (UCSRA & (1 << RXC)) return UDR;
	return 0;
}

//Buzzer

void buzzer_init() {
	BUZZER_DDR |= (1 << BUZZER_PIN);
	BUZZER_PORT &= ~(1 << BUZZER_PIN);
}

void buzzer_win() {
	BUZZER_PORT |= (1 << BUZZER_PIN); _delay_ms(150);
	BUZZER_PORT &= ~(1 << BUZZER_PIN); _delay_ms(100);
	BUZZER_PORT |= (1 << BUZZER_PIN); _delay_ms(150);
	BUZZER_PORT &= ~(1 << BUZZER_PIN);
}

void buzzer_error() {
	BUZZER_PORT |= (1 << BUZZER_PIN); _delay_ms(500);
	BUZZER_PORT &= ~(1 << BUZZER_PIN);
}

void buzzer_tick() {
	BUZZER_PORT |= (1 << BUZZER_PIN); _delay_ms(50);
	BUZZER_PORT &= ~(1 << BUZZER_PIN);
}

//ADC
void adc_init() {
	ADMUX = (1 << REFS0);
	ADCSRA = (1 << ADEN) | (1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0);
}

uint16_t adc_read() {
	ADCSRA |= (1 << ADSC);
	while (ADCSRA & (1 << ADSC));
	return ADCW;
}


//Timer
volatile uint8_t tick_counter = 0;

ISR(TIMER1_COMPA_vect) {
	if(timer_running && remaining_time_ms > 0) {
		if(remaining_time_ms >= 10) remaining_time_ms -= 10;
		else remaining_time_ms = 0;

		//PORT C
		uint8_t active_leds =
		(remaining_time_ms * 8) / current_round_time_ms;
		PORTC = (1 << active_leds) - 1;

		if(remaining_time_ms <= (total_time_ms * 3) / 10) {
			tick_counter++;
			if(tick_counter >= 50) {
				BUZZER_PORT ^= (1 << BUZZER_PIN);
				tick_counter = 0;
			}
		}

		if(remaining_time_ms == 0) {
			timer_running = 0;
			BUZZER_PORT &= ~(1 << BUZZER_PIN);
			PORTC = 0x00;
		}
	}
}


void timer1_init() {
	TCCR1B = (1 << WGM12) | (1 << CS11) | (1 << CS10);
	OCR1A = 1249;
	TIMSK |= (1 << OCIE1A);
}


//EEPROM
typedef struct {
	char name[4];
	uint16_t score;
} Player;

typedef enum
{
	MODE_SINGLE,
	MODE_MULTI

} GameMode;

GameMode currentMode = MODE_SINGLE;

Player top_players[5];

//=================== PUZZLE SYSTEM ===================

typedef enum {
	DIR_UP,
	DIR_DOWN,
	DIR_LEFT,
	DIR_RIGHT
} Direction;

typedef enum
{
	PUZZLE_GO,
	PUZZLE_NOT,
	PUZZLE_NOT_NOT,
	PUZZLE_NOTHING,
	PUZZLE_REVERSE,

	PUZZLE_NOT3,
	PUZZLE_NOT_NOTHING,
	PUZZLE_AND,
	PUZZLE_OR

} PuzzleType;

typedef enum
{
	EASY,
	MEDIUM,
	HARD
} Difficulty;

typedef struct
{
	PuzzleType type;

	Direction dir1;
	Direction dir2;

} Puzzle;

typedef enum
{
	PHASE_EASY,
	PHASE_MEDIUM,
	PHASE_HARD_INTRO,
	PHASE_HARD_RANDOM
} GamePhase;

GamePhase currentPhase = PHASE_EASY;

uint8_t phaseIndex = 0;

Puzzle currentPuzzle;
Difficulty currentDifficulty = EASY;

#define MAX_DECK_SIZE 64


uint8_t deckSize = 0;
uint8_t deckIndex = 0;


uint8_t lastPuzzleIndex = 255;

const char *directionNames[] =
{
	"UP",
	"DOWN",
	"LEFT",
	"RIGHT"
};

void eeprom_write_byte(uint16_t address, uint8_t data) {
	while(EECR & (1<<EEWE));
	EEAR = address;
	EEDR = data;
	EECR |= (1<<EEMWE);
	EECR |= (1<<EEWE);
}

uint8_t eeprom_read_byte(uint16_t address) {
	while(EECR & (1<<EEWE));
	EEAR = address;
	EECR |= (1<<EERE);
	return EEDR;
}

void load_top_players() {
	uint16_t addr = 0;
	for (int i = 0; i < 5; i++) {
		for (int j = 0; j < 3; j++) {
			top_players[i].name[j] = eeprom_read_byte(addr++);
		}
		top_players[i].name[3] = '\0';
		
		uint8_t high_byte = eeprom_read_byte(addr++);
		uint8_t low_byte = eeprom_read_byte(addr++);
		top_players[i].score = (high_byte << 8) | low_byte;
		
		if (top_players[i].score == 0xFFFF) {
			top_players[i].score = 0;
			top_players[i].name[0] = '-';
			top_players[i].name[1] = '-';
			top_players[i].name[2] = '-';
		}
	}
}

void save_top_players() {
	uint16_t addr = 0;
	for (int i = 0; i < 5; i++) {
		for (int j = 0; j < 3; j++) {
			eeprom_write_byte(addr++, top_players[i].name[j]);
		}
		eeprom_write_byte(addr++, (top_players[i].score >> 8) & 0xFF);
		eeprom_write_byte(addr++, top_players[i].score & 0xFF);
	}
}

void update_leaderboard(char* new_name, uint16_t new_score) {
	for (int i = 0; i < 5; i++) {
		if (new_score > top_players[i].score) {
			for (int j = 4; j > i; j--) {
				top_players[j] = top_players[j-1];
			}
			top_players[i].name[0] = new_name[0];
			top_players[i].name[1] = new_name[1];
			top_players[i].name[2] = new_name[2];
			top_players[i].name[3] = '\0';
			top_players[i].score = new_score;
			
			save_top_players();
			break;
		}
	}
}




void system_init(void) {
	
	
	DDRC = 0xFF; PORTC = 0x00; // LED
	DDRA |= (1 << PA1);
	PORTA &= ~(1 << PA1);

	MCUCSR |= (1 << JTD);
	MCUCSR |= (1 << JTD);
	
	buzzer_init();
	uart_init(9600);
	adc_init();
	lcd_init();
	timer1_init();
	sei();
	srand(adc_read());
}

GameMode get_game_mode(char *player_name){
	char mode = 0;
	while(1) {
		lcd_clear();
		lcd_print("1: Single Player");
		lcd_gotoxy(0, 1);
		lcd_print("2: Two Players  ");
		
		uart_print("\r\n--- Not Not Game ---\r\n");
		uart_print("Press 1 for Single Player\r\n");
		uart_print("Press 2 for Two Players\r\n");

		mode = uart_receive_blocking();
		
		if (mode == '1') {
			lcd_clear();
			lcd_print("Enter 3-let Name");
			uart_print("Mode: Single Player. Enter 3-letter name:\r\n");
			
			for(int i = 0; i < 3; i++) {
				player_name[i] = uart_receive_blocking();
				uart_transmit(player_name[i]); // Echo
			}
			player_name[3] = '\0';
			currentMode = MODE_SINGLE;
			return currentMode;
		}
		else if (mode == '2') {
			uart_print("Mode: Two Players (1P vs 2P)\r\n");
			currentMode = MODE_MULTI;
			return currentMode;
		}
	}
}

void setup_game(void) {
	uint16_t adc_val = adc_read();
	uint16_t time_ms = (10 * adc_val) + 500;
	total_time_ms = time_ms;
	remaining_time_ms = time_ms;
	
	total_time = time_ms / 1000;
	if(total_time == 0) total_time = 1;
	
	current_time = total_time;
	led_pattern = 0xFF;
	PORTC = led_pattern;

	startNewRound();

	_delay_ms(1000);
	
	timer_running = 1;
	srand(adc_read());
}

void swapPuzzle(Puzzle *a, Puzzle *b)
{
	Puzzle temp = *a;
	*a = *b;
	*b = temp;
}


uint8_t firstPuzzle = 1;


// void generatePuzzle()
// {

// 	if(firstPuzzle)
//     {
//         firstPuzzle = 0;

//         currentPuzzle.type = PUZZLE_OR;
// 		currentPuzzle.dir1 = DIR_LEFT;
// 		currentPuzzle.dir2 = DIR_UP;

//         return;
//     }


// }
uint8_t comboActive(void)
{
	uint32_t elapsed;

	elapsed = current_round_time_ms - remaining_time_ms;

	return (elapsed <= 1000);
}

Direction getRandomDirection()
{
	return (Direction)((adc_read() + TCNT1 + total_score) % 4);
}
void randomPair(Direction *d1, Direction *d2)
{
	*d1 = getRandomDirection();

	do
	{
		*d2 = getRandomDirection();

	} while(*d1 == *d2);
}
void generatePuzzle()
{
	// ---------- EASY ----------
	if(total_score < 3)
	{
		currentPuzzle.dir1 = getRandomDirection();
		currentPuzzle.dir2 = currentPuzzle.dir1;

		switch(total_score)
		{
			case 0:
			currentPuzzle.type = PUZZLE_GO;
			break;

			case 1:
			currentPuzzle.type = PUZZLE_NOT;
			break;

			case 2:
			currentPuzzle.type = PUZZLE_NOT_NOT;
			break;
		}

		return;
	}

	// ---------- MEDIUM ----------
	if(total_score < 7)
	{
		currentPuzzle.dir1 = getRandomDirection();
		currentPuzzle.dir2 = currentPuzzle.dir1;

		switch(total_score)
		{
			case 3:
			currentPuzzle.type = PUZZLE_NOT3;
			break;

			case 4:
			currentPuzzle.type = PUZZLE_NOTHING;
			break;

			case 5:
			currentPuzzle.type = PUZZLE_NOT_NOTHING;
			break;

			case 6:
			currentPuzzle.type = rand() % 3;      // GO, NOT, NOT2
			break;
		}

		return;
	}

	// ---------- HARD INTRO ----------
	if(currentPhase == PHASE_HARD_INTRO)
	{
		randomPair(&currentPuzzle.dir1, &currentPuzzle.dir2);

		switch(phaseIndex)
		{
			case 0:
			currentPuzzle.type = PUZZLE_AND;
			break;

			case 1:
			currentPuzzle.type = PUZZLE_OR;
			break;

			case 2:
			currentPuzzle.type = PUZZLE_REVERSE;
			currentPuzzle.dir2 = currentPuzzle.dir1;
			break;
		}

		phaseIndex++;

		if(phaseIndex >= 3)
		{
			currentPhase = PHASE_HARD_RANDOM;
		}

		return;
	}

	// ---------- HARD RANDOM ----------

	currentPuzzle.type = rand() % 9;

	if(currentPuzzle.type == PUZZLE_AND ||
	currentPuzzle.type == PUZZLE_OR)
	{
		randomPair(&currentPuzzle.dir1,
		&currentPuzzle.dir2);
	}
	else
	{
		currentPuzzle.dir1 = getRandomDirection();
		currentPuzzle.dir2 = currentPuzzle.dir1;
	}
}


void startNewRound()
{
	uint32_t roundTime = total_time_ms;

	switch(currentDifficulty)
	{
		case EASY:
		roundTime = total_time_ms;
		break;

		case MEDIUM:
		roundTime = (total_time_ms * 2) / 3;
		break;

		case HARD:
		roundTime = total_time_ms / 2;

		if(roundTime < 300)
		roundTime = 300;
		break;
	}

	remaining_time_ms = roundTime;
	current_round_time_ms = roundTime;

	timer_running = 1;

	generatePuzzle();

	showPuzzle();
}
void updateDifficulty()
{
	Difficulty old = currentDifficulty;

	if(total_score < 3)
	{
		currentDifficulty = EASY;
		currentPhase = PHASE_EASY;
	}
	else if(total_score < 7)
	{
		currentDifficulty = MEDIUM;
		currentPhase = PHASE_MEDIUM;
	}
	else
	{
		currentDifficulty = HARD;

		if(old != HARD)
		{
			currentPhase = PHASE_HARD_INTRO;
			phaseIndex = 0;
		}
	}
}

char directionToKey(Direction dir1)
{
	switch(dir1)
	{
		case DIR_UP:
		return 'W';

		case DIR_DOWN:
		return 'S';

		case DIR_LEFT:
		return 'A';

		case DIR_RIGHT:
		return 'D';
	}

	return ' ';
}
uint8_t getPlayer(char key)
{
	switch(key)
	{
		// Player 1
		case 'w':
		case 'W':
		case 'a':
		case 'A':
		case 's':
		case 'S':
		case 'd':
		case 'D':
		return 1;

		// Player 2
		case 'i':
		case 'I':
		case 'j':
		case 'J':
		case 'k':
		case 'K':
		case 'l':
		case 'L':
		return 2;

		default:
		return 0;
	}
}
char convertPlayer2Key(char key)
{
	switch(key)
	{
		case 'i':
		case 'I':
		return 'W';

		case 'k':
		case 'K':
		return 'S';

		case 'j':
		case 'J':
		return 'A';

		case 'l':
		case 'L':
		return 'D';
	}

	return key;
}

Direction reverseDirection(Direction dir1)
{
	switch(dir1)
	{
		case DIR_UP:
		return DIR_DOWN;

		case DIR_DOWN:
		return DIR_UP;

		case DIR_LEFT:
		return DIR_RIGHT;

		case DIR_RIGHT:
		return DIR_LEFT;
	}

	return DIR_UP;
}

uint8_t checkAnswer(char key)
{
	if(key >= 'a' && key <= 'z')
	key -= 32;

	switch(currentPuzzle.type)
	{
		case PUZZLE_GO:

		return key == directionToKey(currentPuzzle.dir1);

		case PUZZLE_NOT:

		return key != directionToKey(currentPuzzle.dir1);

		case PUZZLE_NOT_NOT:

		return key == directionToKey(currentPuzzle.dir1);

		case PUZZLE_NOTHING:
		return 0;
		case PUZZLE_REVERSE:

		return key ==
		directionToKey(
		reverseDirection(currentPuzzle.dir1)
		);
		case PUZZLE_NOT3:
		return key != directionToKey(currentPuzzle.dir1);

		case PUZZLE_NOT_NOTHING:
		return (key=='W' || key=='A' ||
		key=='S' || key=='D');

		case PUZZLE_AND:
		if(currentPuzzle.dir1 == currentPuzzle.dir2)
		return 0;   // Invalid puzzle

		return key == directionToKey(currentPuzzle.dir2);

		case PUZZLE_OR:
		return key != directionToKey(currentPuzzle.dir1);
	}


	return 0;
}

void showPuzzle()
{
	displayPuzzle();
	displayStatus();
}
void displayPuzzle()
{
	lcd_gotoxy(0,0);
	lcd_print("                ");
	lcd_gotoxy(0,0);

	switch(currentPuzzle.type)
	{
		case PUZZLE_GO:
		lcd_print("GO ");
		lcd_print(directionNames[currentPuzzle.dir1]);
		break;

		case PUZZLE_NOT:
		lcd_print("NOT ");
		lcd_print(directionNames[currentPuzzle.dir1]);
		break;

		case PUZZLE_NOT_NOT:
		lcd_print("NOT NOT ");
		lcd_print(directionNames[currentPuzzle.dir1]);
		break;

		case PUZZLE_NOTHING:
		lcd_print("NOTHING");
		break;

		case PUZZLE_REVERSE:
		lcd_print("REV ");
		lcd_print(directionNames[currentPuzzle.dir1]);
		break;

		case PUZZLE_NOT3:
		lcd_print("N3 ");
		lcd_print(directionNames[currentPuzzle.dir1]);
		break;

		case PUZZLE_NOT_NOTHING:
		lcd_print("NOT NTH");
		break;
		case PUZZLE_AND:
		lcd_print("NT ");
		lcd_print(directionNames[currentPuzzle.dir1]);
		lcd_print("&");
		lcd_print(directionNames[currentPuzzle.dir2]);

		break;

		case PUZZLE_OR:
		lcd_print("NT ");
		lcd_print(directionNames[currentPuzzle.dir1]);
		lcd_print("|");
		lcd_print(directionNames[currentPuzzle.dir2]);

		break;
	}
}
void displayStatus()
{
	char buffer[17];

	if(currentMode == MODE_SINGLE)
	{
		sprintf(buffer,"S:%02u %02d%c",
		total_score,
		current_time,
		(currentDifficulty==EASY)?'E':
		(currentDifficulty==MEDIUM)?'M':'H');
	}
	else
	{
		sprintf(buffer, "P1:%02u P2:%02u				",
		score_p1,
		score_p2);
	}

	lcd_gotoxy(0,1);
	lcd_print(buffer);
}


void handle_game_over(char mode, char* player_name) {
	timer_running = 0;
	cli();

	lcd_gotoxy(0, 0);
	lcd_print("Game Over!      ");

	PORTA |= (1 << PA1);
	_delay_ms(1000);
	PORTA &= ~(1 << PA1);
	
	if (mode == '1') {
		load_top_players();
		update_leaderboard(player_name, total_score);
		
		uart_print("\r\n--- TOP 5  LEADERBOARD ---\r\n");
		char p_buffer[32];
		for(int i = 0; i < 5; i++) {
			sprintf(p_buffer, "%d. %s - Score: %u\r\n", i+1, top_players[i].name, top_players[i].score);
			uart_print(p_buffer);
		}
		
		lcd_clear();
		char buffer[16];
		sprintf(buffer, "Score: %u", total_score);
		lcd_print(buffer);
	}
	
	while(1) {
		
	}
}

int main(void) {

	system_init();

	char player_name[4] = {0};
	GameMode mode = get_game_mode(player_name);
	setup_game();

	char buffer[16];

	while (1) {
		char key = uart_receive_nonblocking();
		
		if (timer_running) {
			current_time = (remaining_time_ms + 999) / 1000;
			
			if(key!=0)
			{
				uint8_t player = getPlayer(key);

				if(player == 2)
				key = convertPlayer2Key(key);

				if(checkAnswer(key))
				{
					buzzer_win();

					if(currentMode == MODE_SINGLE)
					{
						if(comboActive())
						{
							total_score += 2;

							lcd_clear();
							lcd_print("COMBO +2!");

							_delay_ms(300);
						}
						else
						{
							total_score++;
						}
					}
					else
					{
						if(player == 1)
						if(comboActive())
						{
							score_p1 += 2;

							lcd_clear();
							lcd_print("COMBO +2!");

							_delay_ms(300);
						}
						else
						{
							score_p1++;
						}
						else if(player == 2)
						if(comboActive())
						{
							score_p2 += 2;

							lcd_clear();
							lcd_print("COMBO +2!");

							_delay_ms(300);
						}
						else
						{
							score_p2++;
						}

						total_score = score_p1 + score_p2;
					}

					if(currentMode == MODE_MULTI)
					{
						if(score_p1 >= 15)
						{
							lcd_clear();
							lcd_print("P1 WINS!");

							uart_print("\r\n=================================\r\n");
							uart_print("*** PLAYER 1 WINS! ***\r\n");

							char buffer[64];
							sprintf(buffer,
							"Final Score:\r\nP1: %u\r\nP2: %u\r\n",
							score_p1,
							score_p2);
							uart_print(buffer);

							uart_print("=================================\r\n");

							buzzer_win();

							while(1);
						}

						if(score_p2 >= 15)
						{
							lcd_clear();
							lcd_print("P2 WINS!");

							uart_print("\r\n=================================\r\n");
							uart_print("*** PLAYER 2 WINS! ***\r\n");

							char buffer[64];
							sprintf(buffer,
							"Final Score:\r\nP1: %u\r\nP2: %u\r\n",
							score_p1,
							score_p2);
							uart_print(buffer);

							uart_print("=================================\r\n");

							buzzer_win();

							while(1);
						}
					}

					updateDifficulty();
					startNewRound();
				}
				else
				{
					buzzer_error();

					if(currentMode == MODE_SINGLE)
					{
						handle_game_over('1', player_name);
					}
					else
					{
						if(player == 1 && score_p1 > 0)
						score_p1--;

						if(player == 2 && score_p2 > 0)
						score_p2--;

						total_score = score_p1 + score_p2;
					}
				}

			}
			
			displayStatus();
		}

		if(remaining_time_ms == 0)
		{
			if(currentMode == MODE_SINGLE)
			{
				if(currentPuzzle.type == PUZZLE_NOTHING)
				{
					if(comboActive())
					{
						total_score += 2;

						lcd_clear();
						lcd_print("COMBO +2!");

						_delay_ms(300);
					}
					else
					{
						total_score++;
					}

					updateDifficulty();

					startNewRound();
				}
				else
				{
					handle_game_over('1', player_name);
				}
			}
			else    // Multiplayer
			{
				if(currentPuzzle.type == PUZZLE_NOTHING)
				{
					score_p1 ++;
					score_p2 ++;
					total_score = score_p1 + score_p2;

					// Nobody pressed anything -> correct
					startNewRound();
				}
				else
				{
					if(score_p1 > 0)
					{
						score_p1--;
					}
					if(score_p2 > 0)
					{
						score_p2--;
					}
					total_score = score_p1 + score_p2;

					// Time expired.
					// Nobody gets a point or penalty.
					startNewRound();
				}
			}
		}

		_delay_ms(10);
	}
	
	return 0;
}
