#pragma once
// Based on Advent_of_Code_2024/source/my_grid2d.h and my_grid_view.h.
// Copyright (c) 2024-2026 adecc Systemhaus GmbH. MIT (original grid design).

#include <algorithm>
#include <compare>
#include <concepts>
#include <cstddef>
#include <limits>
#include <mdspan>
#include <ranges>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>
#include <functional>
#include <string_view>
#include "text_blocks.h"

namespace adecc::domain {
   /// \brief Independent Cartesian coordinate; y increases with the row index.
   struct GridPoint {
      std::size_t x {}, y {};
      std::strong_ordering operator<=>(GridPoint const&) const = default;
      };

   /// \brief Dense row-major grid with lazy straight-line paths.
   /// \details Views borrow storage and must not outlive or survive moving or assigning the grid.
   /// \tparam T Non-bool cell value type.
   template<class T> requires (!std::same_as<T, bool>)
   class Grid2D {
      std::size_t uWidth {}, uHeight {};
      std::vector<T> vecCells;

      static std::size_t CheckedSize(std::size_t uW, std::size_t uH) {
         if(uH && uW > std::numeric_limits<std::size_t>::max() / uH)
            throw std::length_error("Grid extent overflow");
         return uW * uH;
         }

      template<class Cell>
      static auto MakePath(std::mdspan<Cell, std::dextents<std::size_t, 2>> aGrid,
                           GridPoint aStart, int iDx, int iDy) {
         if(iDx < -1 || iDx > 1 || iDy < -1 || iDy > 1 || (!iDx && !iDy))
            throw std::invalid_argument("Invalid grid direction");
         if(aStart.x >= aGrid.extent(1) || aStart.y >= aGrid.extent(0))
            throw std::out_of_range("Grid path origin");
         auto const uMax = std::numeric_limits<std::size_t>::max();
         std::size_t const uX = iDx > 0 ? aGrid.extent(1)-aStart.x :
                               iDx < 0 ? aStart.x+1 : uMax;
         std::size_t const uY = iDy > 0 ? aGrid.extent(0)-aStart.y :
                               iDy < 0 ? aStart.y+1 : uMax;
         return std::views::iota(std::size_t{0}, std::min(uX,uY)) |
            std::views::transform([aGrid,aStart,iDx,iDy](std::size_t uI) -> Cell& {
               auto const uX = iDx > 0 ? aStart.x+uI : iDx < 0 ? aStart.x-uI : aStart.x;
               auto const uY = iDy > 0 ? aStart.y+uI : iDy < 0 ? aStart.y-uI : aStart.y;
               return aGrid[uY,uX];
               });
         }

   public:
      using value_type = T;
      using ViewType = std::mdspan<T, std::dextents<std::size_t,2>>;
      using ConstViewType = std::mdspan<T const, std::dextents<std::size_t,2>>;

      /// \brief Construct an owning rectangular grid.
      /// \param uW Width in cells.
      /// \param uH Height in cells.
      /// \throw std::length_error Extent product exceeds representable size.
      Grid2D(std::size_t uW, std::size_t uH)
         : uWidth(uW), uHeight(uH), vecCells(CheckedSize(uW,uH)) {}
      Grid2D(Grid2D const&) = default;
      Grid2D(Grid2D&& aOther) noexcept
         : uWidth(std::exchange(aOther.uWidth,0)),
           uHeight(std::exchange(aOther.uHeight,0)),
           vecCells(std::move(aOther.vecCells)) {}
      Grid2D& operator=(Grid2D aOther) noexcept {
         std::swap(uWidth,aOther.uWidth);
         std::swap(uHeight,aOther.uHeight);
         vecCells.swap(aOther.vecCells);
         return *this;
         }

      std::size_t Width() const noexcept { return uWidth; }
      std::size_t Height() const noexcept { return uHeight; }
      bool Contains(GridPoint aPoint) const noexcept {
         return aPoint.x < uWidth && aPoint.y < uHeight;
         }
      ViewType View() & noexcept { return ViewType(vecCells.data(),uHeight,uWidth); }
      ConstViewType View() const& noexcept { return ConstViewType(vecCells.data(),uHeight,uWidth); }
      ViewType View() && = delete;
      ConstViewType View() const&& = delete;
      std::span<T> Cells() & noexcept { return vecCells; }
      std::span<T const> Cells() const& noexcept { return vecCells; }
      std::span<T> Cells() && = delete;
      std::span<T const> Cells() const&& = delete;

      /**
      \brief Borrow a contiguous row.
      \param uY Zero-based row index.
      \returns Row span with Width() cells.
      \throw std::out_of_range Invalid row.
      */
      std::span<T> Row(std::size_t uY) & {
         if(uY>=uHeight) throw std::out_of_range("Grid row");
         return Cells().subspan(uY*uWidth,uWidth);
         }
      std::span<T const> Row(std::size_t uY) const& {
         if(uY>=uHeight) throw std::out_of_range("Grid row");
         return Cells().subspan(uY*uWidth,uWidth);
         }
      std::span<T> Row(std::size_t) && = delete;
      std::span<T const> Row(std::size_t) const&& = delete;

      /**
      \brief Construct a rectangular character grid without copying or compacting input.
      \details The decoder defines allowed cell values. LF and CRLF are accepted;
      an unterminated final row is supported. Empty and ragged rows are rejected.
      \tparam F Callable mapping char to T.
      \param svText Complete borrowed input buffer.
      \param aDecode Cell decoder, invoked once per cell.
      \returns Owning row-major grid.
      \throw std::invalid_argument Empty or nonrectangular input.
      \throw Propagates decoder and allocation exceptions.
      */
      template<class F> requires std::invocable<F&,char> &&
         std::convertible_to<std::invoke_result_t<F&,char>,T>
      static Grid2D FromText(std::string_view svText,F&& aDecode) {
         auto const uHeight=CountLines(svText);
         auto svFirst=svText.substr(0,svText.find('\n'));
         if(!svFirst.empty() && svFirst.back()=='\r') svFirst.remove_suffix(1);
         auto const uWidth=svFirst.size();
         if(!uHeight || !uWidth) throw std::invalid_argument("Empty grid");
         Grid2D aGrid(uWidth,uHeight);
         std::size_t uY=0;
         ForEachLine(svText,[&](std::string_view svLine) {
            if(svLine.size()!=uWidth) throw std::invalid_argument("Nonrectangular grid");
            std::ranges::transform(svLine,aGrid.Row(uY++).begin(),[&](char ch) -> T {
               return std::invoke(aDecode,ch);
               });
            });
         return aGrid;
         }

      /// \brief Checked Cartesian access.
      /// \param aPoint Cell coordinate.
      /// \returns Reference to the cell.
      /// \throw std::out_of_range Invalid coordinate.
      T& At(GridPoint aPoint) & {
         if(!Contains(aPoint)) throw std::out_of_range("Grid coordinate");
         return vecCells[aPoint.y*uWidth+aPoint.x];
         }
      T const& At(GridPoint aPoint) const& {
         if(!Contains(aPoint)) throw std::out_of_range("Grid coordinate");
         return vecCells[aPoint.y*uWidth+aPoint.x];
         }
      T const& At(GridPoint) const&& = delete;

      /// \brief Lazy horizontal, vertical or diagonal path to the grid boundary.
      /// \param aStart First cell.
      /// \param iDx Horizontal step (-1, 0, 1).
      /// \param iDy Vertical step (-1, 0, 1).
      /// \returns Sized random-access transform view.
      /// \throw std::invalid_argument Invalid direction.
      /// \throw std::out_of_range Invalid origin.
      auto Path(GridPoint aStart,int iDx,int iDy) & {
         return MakePath(View(),aStart,iDx,iDy);
         }
      auto Path(GridPoint aStart,int iDx,int iDy) const& {
         return MakePath(View(),aStart,iDx,iDy);
         }
      auto Path(GridPoint,int,int) && = delete;
      auto Path(GridPoint,int,int) const&& = delete;
      };
   }
