// SPDX-FileCopyrightText: 2026 adecc Systemhaus GmbH
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#pragma once

#include "parallel_file_io_tbb.h"
#include <boost/filesystem.hpp>
#include <oneapi/tbb/task_arena.h>
#include <oneapi/tbb/task_group.h>
#include <filesystem>
#include <vector>
#include <stdexcept>
#include <utility>

namespace adecc::buildengine {
   /**
   \brief Bounded arena for blocking filesystem operations.
   \details Limits concurrent task execution, not the physical device queue.
   \param iConcurrency Positive maximum concurrency.
   \returns Arena owned by the caller.
   \throw std::invalid_argument Invalid concurrency.
   */
   inline oneapi::tbb::task_arena MakeFilesystemArena(int iConcurrency=8) {
      if(iConcurrency<1) throw std::invalid_argument("Invalid filesystem concurrency");
      return oneapi::tbb::task_arena(iConcurrency);
      }

   /**
   \brief Convert a standard path without a narrow-string round trip.
   \param aPath Standard filesystem path.
   \returns Boost path with native character representation.
   */
   inline boost::filesystem::path ToBoostPath(std::filesystem::path const& aPath) {
      return boost::filesystem::path(aPath.native());
      }

   /**
   \brief Convert a Boost path to a standard filesystem path.
   \param aPath Boost filesystem path.
   \returns Standard path with native character representation.
   */
   inline std::filesystem::path ToStandardPath(boost::filesystem::path const& aPath) {
      return std::filesystem::path(aPath.native());
      }

   namespace detail {
      inline void RemoveBoostEntry(boost::filesystem::path const& aPath) {
         if(!boost::filesystem::remove(aPath))
            throw std::runtime_error("Expected entry disappeared: "+aPath.string());
         }

      inline void DeleteBoostTree(boost::filesystem::path const& aRoot) {
         namespace bfs=boost::filesystem;
         std::vector<bfs::path> vecDirectories,vecFiles;
         for(bfs::directory_iterator aIt(aRoot),aEnd;aIt!=aEnd;++aIt) {
            auto const aStatus=aIt->symlink_status();
            if(bfs::is_symlink(aStatus))
               throw std::runtime_error("Unexpected symbolic link: "+aIt->path().string());
            if(bfs::is_directory(aStatus)) vecDirectories.push_back(aIt->path());
            else vecFiles.push_back(aIt->path());
            }
         // Enumeration is finished before deletion starts. Schedule siblings
         // independently; wait locally, not at a global directory-depth barrier.
         oneapi::tbb::task_group aTasks;
         aTasks.run_and_wait([&] {
            for(auto const& aChild:vecDirectories)
               aTasks.run([aChild] { DeleteBoostTree(aChild); });
            if(vecFiles.size()<64) {
               for(auto const& aPath:vecFiles) RemoveBoostEntry(aPath);
               }
            else {
               oneapi::tbb::parallel_for(
                  oneapi::tbb::blocked_range<std::size_t>(0,vecFiles.size(),32),
                  [&](auto const& aRange) {
                     for(std::size_t uI=aRange.begin();uI<aRange.end();++uI)
                        RemoveBoostEntry(vecFiles[uI]);
                     });
               }
            });
         RemoveBoostEntry(aRoot);
         }
      }

   /**
   \brief Delete immediate child directory trees using Boost and oneTBB.
   \details Root and its immediate ordinary files remain untouched.
   Symbolic links are rejected. Directory entries are classified once using
   their cached status when available. No remove_all call.
   \pre The caller exclusively controls the tree. No mount points, junctions
   or other nonstandard reparse points may exist.
   \param aRoot Working directory.
   \param aArena Initialized or lazily initialized bounded I/O arena.
   \throw boost::filesystem::filesystem_error Filesystem failure.
   \throw std::runtime_error Unexpected missing entry or symbolic link.
   */
   inline void DeleteChildTreesBoost(boost::filesystem::path const& aRoot,
                                     oneapi::tbb::task_arena& aArena) {
      aArena.execute([&] {
         namespace bfs=boost::filesystem;
         std::vector<bfs::path> vecRoots;
         for(bfs::directory_iterator aIt(aRoot),aEnd;aIt!=aEnd;++aIt) {
            auto const aStatus=aIt->symlink_status();
            if(bfs::is_symlink(aStatus))
               throw std::runtime_error("Unexpected symbolic link: "+aIt->path().string());
            if(bfs::is_directory(aStatus)) vecRoots.push_back(aIt->path());
            }
         ParallelIndices(vecRoots.size(),[&](std::size_t uI) {
            detail::DeleteBoostTree(vecRoots[uI]);
            });
         });
      }
   }
