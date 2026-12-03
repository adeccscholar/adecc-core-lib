# adecc OpenXLSX tools

This physical OpenXLSX 0.5.1 adapter implements the backend contract of
adecc::grid::GridModel; cpp_core remains backend-neutral. WorkbookSession
owns XLDocument using RAII; OpenXLSXWorkbook opens or creates a workbook,
creates missing worksheets and offers explicitly selected GridRegion views.
Conversions and optional semantics live at the Excel boundary, while
ranges, iterators, row proxies and sinks remain in cpp_core.

Saving is explicit. See [the build guide](../../Docs/build/OPENXLSX_GRID.md).

SPDX-License-Identifier: LicenseRef-PolyForm-Noncommercial-1.0.0

## Value-based conditional row formatting

`ExcelGridStyle::row_when_equal` is a backend-specific presentation rule
with a typed, zero-based grid column and a string comparison value. The
rule uses an Excel conditional expression over the entire selected row, so
formatting follows the **cell value after sorting and filtering**, not the
original physical row position. The domain can use any label; there are no
BuildEngine-specific status values in the adapter.

```cpp
#include <adecc/openXlsxTools/openxlsx_workbook.h>
#include <adecc/openXlsxTools/openxlsx_grid_style.h>

#include <filesystem>
#include <string>
#include <tuple>
#include <vector>

void WriteExample(std::filesystem::path const& theFile) {
   adecc::openxlsx_grid::OpenXLSXWorkbook theWorkbook;
   theWorkbook.create(theFile,true);
   theWorkbook.rename_sheet("Sheet1","Inventory");
   {
      auto theGrid=theWorkbook.grid("Inventory");
      theGrid.set_captions(std::vector<std::tuple<std::string,float>>{
         {"Component",32.0F},{"State",24.0F}
      });
      adecc::openxlsx_grid::ExcelGridStyle theStyle;
      theStyle.header({.bold=true});
      theStyle.row_when_equal(1U,"Unchanged",
         {.foreground=adecc::openxlsx_grid::RGB{144U,144U,144U}});
      theGrid.set_style(theStyle);
      std::size_t const uRow=theGrid.insertRow();
      theGrid.set<std::string>(uRow,0U,"Sample component");
      theGrid.set<std::string>(uRow,1U,"Unchanged");
   }
   theWorkbook.save();
   theWorkbook.close();
}
```

All grid views release their session leases before explicit workbook save
and close. The session owns OpenXLSX resources through RAII; destructors
do not implicitly persist changes. Styling is installed on `save()`,
and the rule's column index is validated against the selected grid width.

OpenXLSX headers can be provided by either
`<OpenXLSX/OpenXLSX.hpp>` or the legacy `<OpenXLSX.hpp>`
include layout. This intentionally supports existing consumers.
