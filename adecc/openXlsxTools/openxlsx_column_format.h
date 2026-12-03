// SPDX-FileCopyrightText: 2026 adecc Systemhaus GmbH
// SPDX-License-Identifier: LicenseRef-PolyForm-Noncommercial-1.0.0
#pragma once

#include "openxlsx_grid_style.h"

#include <string>

namespace adecc::openxlsx_grid {

// Optional fourth element of a variadic grid caption. The cpp_core grid and
// text backends continue to use only title, width and alignment. XLSX backends
// interpret this Excel-specific presentation description.
struct ExcelColumnFormat {
   std::string number_format;  // Legacy column format; retained for source compatibility.
   ExcelCellStyle cell_style;  // Common style including optional number_format.
};

} // namespace adecc::openxlsx_grid
