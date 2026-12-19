/*
    Copyright 2016-2025 melonDS team

    This file is part of melonDS.

    melonDS is free software: you can redistribute it and/or modify it under
    the terms of the GNU General Public License as published by the Free
    Software Foundation, either version 3 of the License, or (at your option)
    any later version.

    melonDS is distributed in the hope that it will be useful, but WITHOUT ANY
    WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
    FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along
    with melonDS. If not, see http://www.gnu.org/licenses/.
*/

#ifndef ARMJIT_GLOBAL_H
#define ARMJIT_GLOBAL_H

#include "types.h"

#include <stdlib.h>

namespace melonDS
{

namespace ARMJIT_Global
{

#if defined(MELONDS_UWP)
// A 32-bit UWP app often cannot get one 32 MB executable mapping; use a smaller slice.
static constexpr size_t CodeMemorySliceSize = 1024*1024*4;
#else
static constexpr size_t CodeMemorySliceSize = 1024*1024*32;
#endif

void Init();
void DeInit();

void* AllocateCodeMem();
void* CodeWriteAlias(void* codeMem);
void FreeCodeMem(void* codeMem);

#if defined(MELONDS_UWP)
// True if the OS granted executable memory (codeGeneration capability).
bool IsCodeGenAvailable();
#endif

}

}

#endif