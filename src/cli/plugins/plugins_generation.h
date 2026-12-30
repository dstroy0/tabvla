// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// plugins_generation.h: which build of the languages is in place (plugins.c)
#ifndef CLI_PLUGINS_GENERATION_H
#define CLI_PLUGINS_GENERATION_H

// The generation of the languages in place, from 1. A change of any plugin puts another there. Thus what a caller read
// by a grammar is of today where this call gives the generation that it gave before the read
unsigned int cli_languages_generation(void);

#endif
