#pragma once
#include "dspchips/DSPChips.h"

namespace Infector {

extern CBandlimitedTable sintable;
extern CBandlimitedTable sawtable;
extern CBandlimitedTable spstable;
extern CBandlimitedTable sp2table;
extern CBandlimitedTable sqrtable;
extern CBandlimitedTable tritable;
extern CBandlimitedTable hextable;
extern CBandlimitedTable nultable;
extern CBandlimitedTable fm1table;
extern CBandlimitedTable xt1table;
extern CBandlimitedTable xt2table;
extern CBandlimitedTable octtable;
extern CBandlimitedTable prttable;
extern CBandlimitedTable pr2table;
extern CBandlimitedTable pr3table;
extern CBandlimitedTable spltable;
extern CBandlimitedTable smntable;

extern float atanTable[8193];

// Array accessors
extern CBandlimitedTable *tablesA[];
extern CBandlimitedTable *tablesB[];
extern CBandlimitedTable *tablesC[];

void GenerateWaves();

} // namespace Infector
