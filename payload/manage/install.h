#pragma once
#include "catalog.h"

namespace manage {

struct Folders { std::string mods, off; };

Why switch_unit(const Unit& u, const Folders& f);
Why throw_away(const std::vector<Unit>& units, const Folders& f, unsigned n);

Why plan_unit(const Unit& u, Plan* plan);
Why stage(const Unit& u, const Plan& plan, const Folders& f, unsigned n, Meter* meter);
Why place(const Plan& plan, const std::string& inside, const std::vector<Unit>& olds, const Folders& f, unsigned n);

void sweep(const Folders& f, const std::atomic<bool>& stop);
void tidy(const Folders& f);
unsigned free_number(const Folders& f);
std::string staging(const Folders& f, unsigned n);

}
