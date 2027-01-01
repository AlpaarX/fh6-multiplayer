#include "trainer/independent_native.h"
void __attribute__((ms_abi)) trainer_independent_tick(TrainerIndependentNative *s)
{ trainer_independent_native_tick(s); }
