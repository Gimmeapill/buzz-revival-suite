#include "Tables.h"
#include <cmath>
#include <mutex>

namespace Infector {

CBandlimitedTable sintable;
CBandlimitedTable sawtable;
CBandlimitedTable spstable;
CBandlimitedTable sp2table;
CBandlimitedTable sqrtable;
CBandlimitedTable tritable;
CBandlimitedTable hextable;
CBandlimitedTable nultable;
CBandlimitedTable fm1table;
CBandlimitedTable xt1table;
CBandlimitedTable xt2table;
CBandlimitedTable octtable;
CBandlimitedTable prttable;
CBandlimitedTable pr2table;
CBandlimitedTable pr3table;
CBandlimitedTable spltable;
CBandlimitedTable smntable;

CBandlimitedTable *tablesA[] = {&sintable, &tritable, &spstable, &sawtable,
                                &sqrtable, &hextable, &xt1table, &sawtable,
                                &fm1table, &fm1table, &xt2table, &octtable,
                                &prttable, &pr2table, &pr3table, &spltable};
CBandlimitedTable *tablesB[] = {&nultable, &tritable, &sp2table, &sawtable,
                                &sqrtable, &hextable, &xt1table, &sqrtable,
                                &fm1table, &sqrtable, &xt2table, &octtable,
                                &prttable, &pr2table, &pr3table, &smntable};
CBandlimitedTable *tablesC[] = {
    &sintable, &tritable, &sawtable, &spstable, &sqrtable, &octtable, &prttable,
    &pr2table, &pr3table, &hextable, &fm1table, &xt1table, &xt2table};

float atanTable[8193];
float atanTable2[8193];
float atanTable3[8193];
float atanTable4[8193];
float *atanTables[4] = {atanTable, atanTable2, atanTable3, atanTable4};

void GenerateWaves(void) {
  static std::mutex genMutex;
  std::lock_guard<std::mutex> lock(genMutex);

  int i;
  static bool inited = false;
  if (inited)
    return;
  // Set inited=true at the end to prevent race conditions where other instances
  // see it as true before tables are ready.

  for (i = 0; i < 8193; i++) {
    atanTable[i] = float((i - 4096) / 4096.0);
    atanTable2[i] = float(atan(2 * (i - 4096) / 7000.0) * 2 / PI);
    atanTable3[i] = float(
        atan(2 * sin(3 * (i - 4096) / 7000.0) + 2 * (i - 4096) / 7000.0) / PI);
    atanTable4[i] =
        float(sin(sin(3 * (i - 4096) / 7000.0) + (i - 4096) / 7000.0) / 2);
  }

  for (i = 0; i < 2048; i++) {
    float phs = float((i - 1024) / 1024.0);
    intsinetable[i] = int(32768 * (2 * phs * phs - 1));
  }

  float triwave[2048];
  for (i = 0; i < 512; i++) {
    triwave[i] = float(32000 * (i / 512.0));
    triwave[i + 512] = float(32000 * (1 - i / 512.0));
    triwave[i + 1024] = float(-32000 * (i / 512.0));
    triwave[i + 1536] = float(-32000 * (1 - i / 512.0));
  }
  tritable.m_pBuffer = triwave;
  tritable.m_nBufSize = 2048;
  tritable.Make(2, 0.25);

  float nulwave[2048];
  for (i = 0; i < 2048; i++)
    nulwave[i] = 0.0f;
  nultable.m_pBuffer = nulwave;
  nultable.m_nBufSize = 2048;
  nultable.Make(16, 0.5);

  float sinwave[2048];
  for (i = 0; i < 2048; i++)
    sinwave[i] = float(32000 * sin(i / 1024.0 * PI));
  sintable.m_pBuffer = sinwave;
  sintable.m_nBufSize = 2048;
  sintable.Make(8.0f, 0.5f);

  float sawwave[2048];
  for (i = 0; i < 2048; i++)
    sawwave[i] = float(32000 * (i / 1024.0 - 1.0));
  sawtable.m_pBuffer = sawwave;
  sawtable.m_nBufSize = 2048;
  sawtable.Make(1.1f, 0.25f);

  float splwave[2048];
  for (i = 0; i < 2048; i++)
    splwave[i] = float(i < 1024 ? 32000 - 32000 * (i / 1024.0) : 0);
  spltable.m_pBuffer = splwave;
  spltable.m_nBufSize = 2048;
  spltable.Make(1.08f, 0.25f);

  float smnwave[2048];
  for (i = 0; i < 2048; i++)
    smnwave[i] = float(i < 1024 ? 32000 * (i / 1024.0) : 0);
  smntable.m_pBuffer = smnwave;
  smntable.m_nBufSize = 2048;
  smntable.Make(1.1f, 0.25f);

  float spswave[2048];
  for (i = 0; i < 2048; i++)
    spswave[i] = float(32000 * (0.125 * fmod(4 * i / 1024.0 + 1.0, 2.0) +
                                0.125 * fmod(2 * i / 1024.0 + 1.0, 2.0) +
                                0.750 * fmod(i / 1024.0 + 1.0, 2.0) - 1.0));
  spstable.m_pBuffer = spswave;
  spstable.m_nBufSize = 2048;
  spstable.Make(1.3f, 0.25f);

  float sp2wave[2048];
  for (i = 0; i < 2048; i++)
    sp2wave[i] = float(-32000 * (0.125 * fmod(4 * i / 1024.0 + 1.0, 2.0) +
                                 0.275 * fmod(2 * i / 1024.0 + 1.0, 2.0) +
                                 0.600 * fmod(i / 1024.0 + 1.0, 2.0) - 1.0));
  sp2table.m_pBuffer = sp2wave;
  sp2table.m_nBufSize = 2048;
  sp2table.Make(1.3f, 0.25f);

  float fm1wave[2048];
  for (i = 0; i < 2048; i++)
    fm1wave[i] = float(32000 * sin((i - 1024) * PI / 2048 +
                                   PI * cos((i - 1024) * PI * 4 / 2048)));
  fm1table.m_pBuffer = fm1wave;
  fm1table.m_nBufSize = 2048;
  fm1table.Make(1.5f, 0.25f);

  float xt1wave[2048];
  for (i = 0; i < 2048; i++)
    xt1wave[i] = float(32000 * sin(i * 4 * PI / 1024 * sin(i * PI / 1024)));
  xt1table.m_pBuffer = xt1wave;
  xt1table.m_nBufSize = 2048;
  xt1table.Make(1.5f, 0.25f);

  float xt2wave[2048];
  for (i = 0; i < 2048; i++)
    xt2wave[i] =
        float(32000 * sin(i * 2 * PI / 1024 *
                          (sin(i * 3 * PI / 1024) + sin(i * 4 * PI / 1024))));
  xt2table.m_pBuffer = xt2wave;
  xt2table.m_nBufSize = 2048;
  xt2table.Make(1.5f, 0.25f);

  float octwave[2048];
  for (i = 0; i < 2048; i++) {
    double sum = 0;
    for (int j = 1; j < 8; j++)
      sum += sin((1 << j) * i * 2 * PI / 1024);
    octwave[i] = (float)(32000 * sum / 7);
  }
  octtable.m_pBuffer = octwave;
  octtable.m_nBufSize = 2048;
  octtable.Make(2.0f, 0.25f);

  float prtwave[2048];
  for (i = 0; i < 2048; i++) {
    double sum = 0;
    for (int j = 1; j <= 3; j++)
      sum += sin(j * i * 2 * PI / 1024);
    prtwave[i] = (float)(32000 * sum / 3);
  }
  prttable.m_pBuffer = prtwave;
  prttable.m_nBufSize = 2048;
  prttable.Make(4.0f, 0.25f);

  float pr2wave[2048];
  for (i = 0; i < 2048; i++) {
    double sum = 0;
    for (int j = 3; j <= 6; j++)
      sum += sin(j * i * 2 * PI / 1024);
    pr2wave[i] = (float)(32000 * sum / 3);
  }
  pr2table.m_pBuffer = pr2wave;
  pr2table.m_nBufSize = 2048;
  pr2table.Make(4.0f, 0.25f);

  float pr3wave[2048];
  for (i = 0; i < 2048; i++) {
    static int partials[8] = {1, 2, 3, 4, 6, 8, 12, 16};
    double sum = 0;
    for (int j = 0; j < 8; j++)
      sum += sin(partials[j] * i * 2 * PI / 1024);
    pr3wave[i] = (float)(32000 * sum / 3);
  }
  pr3table.m_pBuffer = pr3wave;
  pr3table.m_nBufSize = 2048;
  pr3table.Make(4.0f, 0.25f);

  float hexwave[2048];
  for (i = 0; i < 256; i++) {
    hexwave[i] = (float)(32000 * (i / 256.0));
    hexwave[i + 256] = (float)32000;
    hexwave[i + 512] = (float)32000;
    hexwave[i + 768] = (float)(32000 * (1 - i / 256.0));
    hexwave[i + 1024] = (float)(-32000 * (i / 256.0));
    hexwave[i + 1280] = (float)-32000;
    hexwave[i + 1536] = (float)-32000;
    hexwave[i + 1792] = (float)(-32000 * (1 - i / 256.0));
  }
  hextable.m_pBuffer = hexwave;
  hextable.m_nBufSize = 2048;
  hextable.Make(1.64f, 0.25f);

  float sqrwave[2048];
  for (i = 0; i < 2048; i++)
    sqrwave[i] = float(i < 1024 ? -32000 : 32000);
  sqrtable.m_pBuffer = sqrwave;
  sqrtable.m_nBufSize = 2048;
  sqrtable.Make(1.1f, 0.25);

  inited = true;
}

} // namespace Infector
