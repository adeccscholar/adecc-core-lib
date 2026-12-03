// SPDX-FileCopyrightText: 2026 adecc Systemhaus GmbH
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#pragma once

#include <oneapi/tbb/blocked_range.h>
#include <oneapi/tbb/parallel_for.h>
#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <limits>
#include <numeric>
#include <span>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#include <fstream>
#include <utility>

namespace adecc::buildengine {
   /**
   \brief Execute independent indexed operations with oneTBB.
   \details Each index is visited exactly once on successful completion.
   \tparam F Indexed operation, safe for concurrent invocation.
   \param uCount Number of operations.
   \param aFunction Indexed operation.
   \throw Propagates operation exceptions.
   */
   template<class F>
   void ParallelIndices(std::size_t uCount, F const& aFunction) {
      oneapi::tbb::parallel_for(
         oneapi::tbb::blocked_range<std::size_t>(0,uCount,1),
         [&aFunction](auto const& aRange) {
            for(std::size_t uI=aRange.begin();uI<aRange.end();++uI) aFunction(uI);
            });
      }

   /**
   \brief Write already serialized buffers in source order using a binary stream.
   \details No platform API, implicit newline conversion, or concurrent access
   to one stream. The caller owns the buffers until this function returns.
   \param aPath Output file.
   \param aBuffers Ordered byte buffers.
   \throw std::ios_base::failure Open, write or close failure.
   */
   inline void WriteOrderedBuffers(std::filesystem::path const& aPath,
                                   std::span<std::string const> aBuffers) {
      std::ofstream aFile(aPath,std::ios::binary|std::ios::trunc);
      aFile.exceptions(std::ios::failbit|std::ios::badbit);
      for(auto const& strBuffer:aBuffers) {
         if(strBuffer.size()>static_cast<std::size_t>(std::numeric_limits<std::streamsize>::max()))
            throw std::length_error("Buffer exceeds streamsize");
         aFile.write(strBuffer.data(),static_cast<std::streamsize>(strBuffer.size()));
         }
      aFile.close();
      }

   /**
   \brief Remove descendant trees in parallel, retaining root and root files.
   \details Each directory is enumerated once. Files are removed in the same
   task that discovers them; directories are removed bottom-up after all
   children complete. Symbolic links are never traversed.
   \pre The caller exclusively controls the working tree; no mount points,
   junctions or other non-standard reparse points may exist in it.
   \param aRoot Working directory.
   \throw std::filesystem::filesystem_error Filesystem failure.
   \throw std::runtime_error Unexpected missing entry or symbolic link.
   */
   inline void DeleteChildTrees(std::filesystem::path const& aRoot) {
      namespace fs=std::filesystem;
      std::vector<std::vector<fs::path>> vecLevels(1);
      for(auto const& aEntry:fs::directory_iterator(aRoot)) {
         auto const aStatus=aEntry.symlink_status();
         if(fs::is_symlink(aStatus))
            throw std::runtime_error("Unexpected symbolic link: "+aEntry.path().string());
         if(fs::is_directory(aStatus)) vecLevels.front().push_back(aEntry.path());
         }
      while(!vecLevels.back().empty()) {
         auto const& vecCurrent=vecLevels.back();
         std::vector<std::vector<fs::path>> vecChildren(vecCurrent.size());
         ParallelIndices(vecCurrent.size(),[&](std::size_t uI) {
            for(auto const& aEntry:fs::directory_iterator(vecCurrent[uI])) {
               auto const aStatus=aEntry.symlink_status();
               if(fs::is_symlink(aStatus))
                  throw std::runtime_error("Unexpected symbolic link: "+aEntry.path().string());
               if(fs::is_directory(aStatus)) vecChildren[uI].push_back(aEntry.path());
               else if(!fs::remove(aEntry.path()))
                  throw std::runtime_error("Expected entry disappeared: "+aEntry.path().string());
               }
            });
         std::vector<fs::path> vecNext;
         for(auto& vecChild:vecChildren)
            for(auto& aPath:vecChild) vecNext.push_back(std::move(aPath));
         if(vecNext.empty()) break;
         vecLevels.push_back(std::move(vecNext));
         }
      for(auto aIt=vecLevels.rbegin();aIt!=vecLevels.rend();++aIt)
         ParallelIndices(aIt->size(),[&](std::size_t uI) {
            if(!fs::remove((*aIt)[uI]))
               throw std::runtime_error("Expected directory disappeared: "+(*aIt)[uI].string());
            });
      }

   }
