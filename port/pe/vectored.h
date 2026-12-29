#pragma once
#include "abi.h"

namespace vp {
namespace pe {

struct Context;
const Table* vectored_table();
bool vectored_ask(void* record, Context* c);

}
}
