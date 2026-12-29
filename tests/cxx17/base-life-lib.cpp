#include "base-life.h"
long events;
void note(int n) { events = events * 10 + n; }
FirstBase::FirstBase(int n) : first(n) { note(n); }
SecondBase::SecondBase(int n) : second(n) { note(n); }
FirstBase::~FirstBase() { note(first + 4); }
SecondBase::~SecondBase() { note(second + 4); }
EmptyBase::EmptyBase() { note(1); }
EmptyBase::~EmptyBase() { note(5); }
