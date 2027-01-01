#pragma once

enum Handling { FallThrough, Consume, Propagate, Translate };
struct OtherError { int value; };

extern unsigned long events, before_handler;
extern int received;
void destroy_subject(int fault, Handling action, bool early);
void swallow_default();
