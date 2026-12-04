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

The consuming project supplies the package's `include` directory, not an
internal header subdirectory. OpenXLSX headers are included using the full
package-relative name `#include <OpenXLSX/OpenXLSX.hpp>`.

## Shared number, date, and currency formatting

`ExcelCellStyle::number_format` is an optional OOXML number-format code.
It is shared by ordinary cell appearance, column defaults, and conditional
Excel differential formats. An absent value preserves an existing format;
an explicitly empty value is invalid. Examples:

```cpp
adecc::openxlsx_grid::ExcelCellStyle theDateStyle{
   .number_format="yyyy-mm-dd"
};
adecc::openxlsx_grid::ExcelCellStyle theCurrencyStyle{
   .foreground=adecc::openxlsx_grid::RGB{40U,70U,110U},
   .number_format="#,##0.00 \"EUR\""
};
```

The existing `ExcelColumnFormat::number_format` string remains source
compatible. A new `ExcelColumnFormat::cell_style` can additionally provide
foreground, background, font attributes and an optional number format.
If both paths specify different number-format strings, the backend raises
`std::invalid_argument` instead of silently overriding the caller.

Column defaults are combined with alignment and automatic value-type
formatting using the shared copy-on-write format cache. A conditional style
only supplies explicitly configured properties; it cannot erase unrelated
column formatting. Custom differential number formats are written with both
`numFmtId` and `formatCode`.

For example, the fourth element of a caption tuple can specify the
column presentation:

```cpp
using namespace adecc::openxlsx_grid;
ExcelColumnFormat theColumn{
   .cell_style=ExcelCellStyle{
      .bold=true,
      .number_format="yyyy-mm-dd"
   }
};
```

This feature has not yet been verified by a bcc64x Release build or an
Excel interoperability test.


## Report worksheet introduction

`OpenXLSXWorkbook::set_sheet_intro(sheet,title,description,columns)` is a
generic report-layout helper. It uses merged cells across the supplied number
of table columns: a styled title at row 1 and a wrapped explanation in rows
2-3. A grid can subsequently start at row 5 using
`workbook.grid(sheet,5U,1U)`. The helper creates owned, copy-on-write styles
for the title and description and never retains worksheet handles beyond
the call. The sheet must already exist; call `add_sheet` when needed.

Use `ExcelGridStyle::header` for strongly contrasted table headings and
`ExcelGridStyle::row_pattern` for alternating accessible row backgrounds.
The conditional formatting patterns follow data rows if reordered by Excel.
The helper is not specific to BuildEngine notifications.

**Verification:** C++Builder 13/bcc64x compilation and Excel rendering
remain [not verified].
