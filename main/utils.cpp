/*
* Utility functions.
*/

#include "utils.h"

//delay milliseconds
void delay_ms(uint32_t ms)
{
	vTaskDelay(ms / portTICK_PERIOD_MS);
}

//return current microseconds
long get_usecs(void)
{
	struct timeval t;
	gettimeofday(&t, NULL);
	return t.tv_sec * 1000000 + t.tv_usec;
}

//return the difference between startTime and currentTime in seconds
double secondsElapsed(long startTime, long currentTime)
{
	double dur = ((double)(currentTime - startTime)) / 1000000;
	return dur;
}

long random(long howbig)
{
	if (howbig == 0)
	{
		return 0;
	}
	return esp_random() % howbig;
}

long random(long howsmall, long howbig)
{
	if (howsmall >= howbig)
	{
		return howsmall;
	}
	long diff = howbig - howsmall;
	return random(diff) + howsmall;
}
