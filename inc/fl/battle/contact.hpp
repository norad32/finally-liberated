#pragma once

struct Unit;

bool inContact(const Unit & attacker, const Unit & target);
bool inContactAt(const Unit & attacker, const Unit & target, int altitude);
