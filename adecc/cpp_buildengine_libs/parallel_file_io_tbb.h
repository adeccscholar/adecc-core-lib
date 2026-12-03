// SPDX-FileCopyrightText: 2026 adecc Systemhaus GmbH
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#pragma once

#include <oneapi/tbb/blocked_range.h>
#include <oneapi/tbb/parallel_for.h>
#include <oneapi/tbb/task_group.h>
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

   namespace detail {
      /**
      \brief Delete one exclusively owned subtree.
      \details Enumerate before mutating; independent child directories are
      scheduled recursively and leaf files in large directories are batched.
      \param aRoot Directory to delete.
      \throw std::filesystem::filesystem_error Filesystem failure.
      */
      inline void DeleteTree(std::filesystem::path const& aRoot) {
         namespace fs=std::filesystem;
         std::vector<fs::path> vecDirectories,vecFiles;
         for(auto const& aEntry:fs::directory_iterator(aRoot)) {
            auto const aStatus=aEntry.symlink_status();
            if(fs::is_symlink(aStatus))
               throw std::runtime_error("Unexpected symbolic link: "+aEntry.path().string());
            if(fs::is_directory(aStatus)) vecDirectories.push_back(aEntry.path());
            else vecFiles.push_back(aEntry.path());
            }
         auto RemoveFile=[&](std::size_t uI) {
            if(!fs::remove(vecFiles[uI]))
               throw std::runtime_error("Expected entry disappeared: "+vecFiles[uI].string());
            };
         oneapi::tbb::task_group aTasks;
         // Use run_and_wait so that any scheduling or file-removal exception
         // is propagated only after all child tasks have completed/cancelled.
         aTasks.run_and_wait([&] {
            for(auto const& aChild:vecDirectories)
               aTasks.run([aChild] { DeleteTree(aChild); });
            if(vecFiles.size()<64) {
               for(std::size_t uI=0;uI<vecFiles.size();++uI) RemoveFile(uI);
               }
            else {
               oneapi::tbb::parallel_for(
                  oneapi::tbb::blocked_range<std::size_t>(0,vecFiles.size(),32),
                  [&](auto const& aRange) {
                     for(std::size_t uI=aRange.begin();uI<aRange.end();++uI) RemoveFile(uI);
                     });
               }
            });
         if(!fs::remove(aRoot))
            throw std::runtime_error("Expected directory disappeared: "+aRoot.string());
         }
      }

   /**
   \brief Remove descendant trees in parallel, retaining root and root files.
   \details Independent subtrees complete without global level barriers.
   Symbolic links are rejected, never traversed.
   \pre The caller exclusively controls the working tree; no mount points,
   junctions or other non-standard reparse points may exist in it.
   \param aRoot Working directory.
   \throw std::filesystem::filesystem_error Filesystem failure.
   \throw std::runtime_error Unexpected missing entry or symbolic link.
   */
   inline void DeleteChildTrees(std::filesystem::path const& aRoot) {
      namespace fs=std::filesystem;
      std::vector<fs::path> vecRoots;
      for(auto const& aEntry:fs::directory_iterator(aRoot)) {
         auto const aStatus=aEntry.symlink_status();
         if(fs::is_symlink(aStatus))
            throw std::runtime_error("Unexpected symbolic link: "+aEntry.path().string());
         if(fs::is_directory(aStatus)) vecRoots.push_back(aEntry.path());
         }
      ParallelIndices(vecRoots.size(),[&](std::size_t uI) {
         detail::DeleteTree(vecRoots[uI]);
         });
      }
   }
