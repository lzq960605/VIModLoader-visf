#pragma once
#include "catalog.h"

namespace manage {

std::string version_of(const Unit& u, const std::vector<Leaf>& leaves);
std::string plain_name(const std::string& name);

}
