/*
 * Stopwatch_Dual_Mode.c
 *
 * Created:
 * Author:
 */

#define F_CPU 16000000UL
#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/delay.h>

/* Global variables for time */
unsigned char seconds = 0;
unsigned char minutes = 0;
unsigned char hours   = 0;

/* Mode flag: 0 = Increment, 1 = Countdown */
unsigned char g_mode = 0;

/* Function Prototypes */
void Timer1_CTC_Init(void);
void INT0_Init(void);
void INT1_Init(void);
void INT2_Init(void);
void Display_Update(void);
void Buttons_Check(void);

int main(void)
{
	/* Configure PORTC (PC0-PC3) as output pins -> connected to 7447 BCD decoder */
	DDRC |= 0x0F;
	PORTC &= 0xF0;

	/* Configure PORTA (PA0-PA5) as output pins -> enable transistors of the 6 digits */
	DDRA |= 0x3F;
	PORTA &= 0xC0; // all digits disabled initially

	/* Configure PD0 (Buzzer), PD4 (Increment LED), PD5 (Countdown LED) as outputs */
	DDRD |= (1<<PD0) | (1<<PD4) | (1<<PD5);
	PORTD &= ~((1<<PD0) | (1<<PD4) | (1<<PD5));

	/* PD2 (Reset/INT0) input with internal pull-up */
	DDRD  &= ~(1<<PD2);
	PORTD |= (1<<PD2);

	/* PD3 (Pause/INT1) input - external pull-down already used, so no internal pull-up */
	DDRD &= ~(1<<PD3);

	/* PORTB buttons: PB0,PB1(hours) PB3,PB4(minutes) PB5,PB6(seconds) PB7(mode) PB2(Resume/INT2)
	 * all inputs with internal pull-up resistors */
	DDRB  &= 0x00;
	PORTB |= 0xFF;

	/* Increment mode LED ON by default (Increment is default mode) */
	PORTD |= (1<<PD4);

	/* Initialize external interrupts */
	INT0_Init();
	INT1_Init();
	INT2_Init();

	/* Initialize Timer1 CTC mode for exact 1 second */
	Timer1_CTC_Init();

	/* Enable global interrupts (I-Bit in SREG) */
	SREG |= (1<<7);

	while(1)
	{
		Buttons_Check();
		Display_Update();
	}
}

/*
 * INT0 -> Reset button on PD2, Falling Edge, internal pull-up
 */
void INT0_Init(void)
{
	GICR  |= (1<<INT0);     // enable external interrupt INT0
	MCUCR |= (1<<ISC01);    // ISC01=1, ISC00=0 -> falling edge triggers interrupt
	MCUCR &= ~(1<<ISC00);
}

/*
 * INT1 -> Pause button on PD3, Rising Edge, external pull-down
 */
void INT1_Init(void)
{
	GICR  |= (1<<INT1);                  // enable external interrupt INT1
	MCUCR |= (1<<ISC11) | (1<<ISC10);    // rising edge
}

/*
 * INT2 -> Resume button on PB2, Falling Edge, internal pull-up
 */
void INT2_Init(void)
{
	GICR   |= (1<<INT2);    // enable external interrupt INT2
	MCUCSR &= ~(1<<ISC2);   // ISC2=0 -> falling edge
}

/*
 * Timer1 CTC mode: F_CPU=16MHz, Prescaler=1024
 * Timer freq = 16,000,000 / 1024 = 15625 Hz -> Ttick = 64us
 * For 1 second: 15625 ticks needed -> OCR1A = 15624 (counting starts from 0)
 */
void Timer1_CTC_Init(void)
{
	TCNT1  = 0;
	OCR1A  = 15624;
	TIMSK |= (1<<OCIE1A);                 // enable Timer1 Compare Match A interrupt
	TCCR1A = (1<<FOC1A);                  // non-PWM mode
	TCCR1B = (1<<WGM12) | (1<<CS12) | (1<<CS10); // CTC mode, prescaler=1024
}

/* ============ ISRs ============ */

ISR(INT0_vect) // Reset
{
	seconds = 0;
	minutes = 0;
	hours   = 0;
	PORTD &= ~(1<<PD0); // buzzer off
}

ISR(INT1_vect) // Pause -> stop the timer clock (remove prescaler bits)
{
	TCCR1B &= ~((1<<CS12) | (1<<CS11) | (1<<CS10));
}

ISR(INT2_vect) // Resume -> re-enable the timer clock (prescaler=1024)
{
	TCCR1B |= (1<<CS12) | (1<<CS10);
}

ISR(TIMER1_COMPA_vect) // fires exactly every 1 second
{
	if(g_mode == 0) // Increment Mode
	{
		seconds++;
		if(seconds == 60)
		{
			seconds = 0;
			minutes++;
			if(minutes == 60)
			{
				minutes = 0;
				hours++;
				if(hours == 24) hours = 0;
			}
		}
	}
	else // Countdown Mode - معالجة إنقاص الساعات/الدقائق/الثواني لمنع الـ Underflow
	{
		if (seconds == 0)
		{
			if (minutes == 0)
			{
				if (hours == 0)
				{
					// تفعيل البزر عند الوصول للصفر الكامل
					PORTD |= (1 << PD0);
				}
				else
				{
					hours--;
					minutes = 59;
					seconds = 59;
				}
			}
			else
			{
				minutes--;
				seconds = 59;
			}
		}
		else
		{
			seconds--;
		}
	}
}

/* ============ Buttons (polled, debounced) ============ */

void Buttons_Check(void)
{
	/* Mode Toggle PB7 */
	if(!(PINB & (1<<PB7)))
	{
		_delay_ms(30);
		if(!(PINB & (1<<PB7)))
		{
			g_mode ^= 1;
			if(g_mode == 0) { PORTD |= (1<<PD4); PORTD &= ~(1<<PD5); }
			else            { PORTD |= (1<<PD5); PORTD &= ~(1<<PD4); }
			while(!(PINB & (1<<PB7)));
		}
	}

	/* Hours ++  PB1 */
	if(!(PINB & (1<<PB1))) { _delay_ms(30); if(!(PINB & (1<<PB1))) { hours = (hours==23)?0:hours+1; while(!(PINB & (1<<PB1))); } }
	/* Hours --  PB0 */
	if(!(PINB & (1<<PB0))) { _delay_ms(30); if(!(PINB & (1<<PB0))) { hours = (hours==0)?23:hours-1; while(!(PINB & (1<<PB0))); } }
	/* Minutes ++ PB4 */
	if(!(PINB & (1<<PB4))) { _delay_ms(30); if(!(PINB & (1<<PB4))) { minutes = (minutes==59)?0:minutes+1; while(!(PINB & (1<<PB4))); } }
	/* Minutes -- PB3 */
	if(!(PINB & (1<<PB3))) { _delay_ms(30); if(!(PINB & (1<<PB3))) { minutes = (minutes==0)?59:minutes-1; while(!(PINB & (1<<PB3))); } }
	/* Seconds ++ PB6 */
	if(!(PINB & (1<<PB6))) { _delay_ms(30); if(!(PINB & (1<<PB6))) { seconds = (seconds==59)?0:seconds+1; while(!(PINB & (1<<PB6))); } }
	/* Seconds -- PB5 */
	if(!(PINB & (1<<PB5))) { _delay_ms(30); if(!(PINB & (1<<PB5))) { seconds = (seconds==0)?59:seconds-1; while(!(PINB & (1<<PB5))); } }
}

/* ============ Multiplexed 7-Segment Display ============ */
/* ترتيب العرض الجديد: تم عكس مكان الساعات والثواني
 * من الشمال لليمين: ثواني عشرات - ثواني آحاد - دقايق عشرات - دقايق آحاد - ساعات عشرات - ساعات آحاد */
void Display_Update(void)
{
	unsigned char digit_hours_tens   = hours   / 10;
	unsigned char digit_hours_ones   = hours   % 10;
	unsigned char digit_minutes_tens = minutes / 10;
	unsigned char digit_minutes_ones = minutes % 10;
	unsigned char digit_seconds_tens = seconds / 10;
	unsigned char digit_seconds_ones = seconds % 10;

	unsigned char digits[6] = {
		digit_hours_ones,    // PA0 -> بدل الثواني آحاد
		digit_hours_tens,    // PA1 -> بدل الثواني عشرات
		digit_minutes_ones,  // PA2 -> ثابتة في النص
		digit_minutes_tens,  // PA3 -> ثابتة في النص
		digit_seconds_ones,  // PA4 -> بدل الساعات آحاد
		digit_seconds_tens   // PA5 -> بدل الساعات عشرات
	};

	unsigned char i;
	for(i = 0; i < 6; i++)
	{
		PORTA = (PORTA & 0xC0) | (1<<i);          // enable ONLY digit i
		PORTC = (PORTC & 0xF0) | (digits[i] & 0x0F); // send its BCD value
		_delay_ms(2);                              // persistence of vision
		PORTA &= 0xC0;                              // disable before switching
	}
}
