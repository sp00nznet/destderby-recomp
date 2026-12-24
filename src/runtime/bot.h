/* The test player (bot.c): a mailbox or --keys line of its own, and a step every few ms. */
#pragma once
int bot_command(const char* line);
void bot_step(double t);
