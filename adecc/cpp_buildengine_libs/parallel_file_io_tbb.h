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

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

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

#if defined(_WIN32)
   namespace detail {
      class FileHandle {
         HANDLE aHandle;
      public:
         explicit FileHandle(HANDLE aValue) : aHandle(aValue) {
            if(aHandle==INVALID_HANDLE_VALUE)
               throw std::system_error(static_cast<int>(GetLastError()),std::system_category(),"CreateFileW");
            }
         FileHandle(FileHandle const&)=delete;
         FileHandle& operator=(FileHandle const&)=delete;
         ~FileHandle() { if(aHandle!=INVALID_HANDLE_VALUE) CloseHandle(aHandle); }
         HANDLE Get() const noexcept { return aHandle; }
         void Close() {
            HANDLE const aOld=aHandle;
            aHandle=INVALID_HANDLE_VALUE;
            if(!CloseHandle(aOld))
               throw std::system_error(static_cast<int>(GetLastError()),std::system_category(),"CloseHandle");
            }
         };

      inline void Seek(HANDLE aFile,std::size_t uOffset) {
         if(uOffset>static_cast<unsigned long long>(std::numeric_limits<LONGLONG>::max()))
            throw std::length_error("File offset exceeds Windows limit");
         LARGE_INTEGER aOffset{};
         aOffset.QuadPart=static_cast<LONGLONG>(uOffset);
         if(!SetFilePointerEx(aFile,aOffset,nullptr,FILE_BEGIN))
            throw std::system_error(static_cast<int>(GetLastError()),std::system_category(),"SetFilePointerEx");
         }
      }

   /**
   \brief Write ordered byte buffers to disjoint offsets of one Windows file.
   \details Pre-size once; each worker owns an independent synchronous file
   handle and file pointer. Buffers must already contain the desired line endings.
   No durability flush is performed (same buffered semantics as ordinary streams).
   \param aPath Output file.
   \param aBuffers Immutable ordered buffers.
   \throw std::system_error Native I/O failure.
   \throw std::length_error File size overflow.
   */
   inline void WriteOrderedBuffers(std::filesystem::path const& aPath,
                                   std::span<std::string const> aBuffers) {
      std::vector<std::size_t> vecOffsets(aBuffers.size()+1);
      for(std::size_t uI=0;uI<aBuffers.size();++uI) {
         if(aBuffers[uI].size()>std::numeric_limits<std::size_t>::max()-vecOffsets[uI])
            throw std::length_error("File size overflow");
         vecOffsets[uI+1]=vecOffsets[uI]+aBuffers[uI].size();
         }
      {
         detail::FileHandle aFile(CreateFileW(aPath.c_str(),GENERIC_WRITE,FILE_SHARE_WRITE,
            nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr));
         detail::Seek(aFile.Get(),vecOffsets.back());
         if(!SetEndOfFile(aFile.Get()))
            throw std::system_error(static_cast<int>(GetLastError()),std::system_category(),"SetEndOfFile");
         aFile.Close();
         }
      ParallelIndices(aBuffers.size(),[&](std::size_t uI) {
         auto const& strBuffer=aBuffers[uI];
         if(strBuffer.empty()) return;
         detail::FileHandle aFile(CreateFileW(aPath.c_str(),GENERIC_WRITE,FILE_SHARE_WRITE,
            nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));
         detail::Seek(aFile.Get(),vecOffsets[uI]);
         std::size_t uDone=0;
         while(uDone<strBuffer.size()) {
            DWORD const uRequest=static_cast<DWORD>(std::min<std::size_t>(
               strBuffer.size()-uDone,16u*1024u*1024u));
            DWORD uWritten=0;
            if(!WriteFile(aFile.Get(),strBuffer.data()+uDone,uRequest,&uWritten,nullptr))
               throw std::system_error(static_cast<int>(GetLastError()),std::system_category(),"WriteFile");
            if(!uWritten) throw std::runtime_error("WriteFile made no progress");
            uDone+=uWritten;
            }
         aFile.Close();
         });
      }

   /**
   \brief Delete descendant trees with parallel file and bottom-up directory phases.
   \details Retains the root and its immediate files. Directory reparse points
   are removed as links, never traversed. Caller must exclusively own the tree.
   \param aRoot Working directory.
   \throw std::filesystem::filesystem_error Filesystem failure.
   \throw std::system_error Attribute query failure.
   */
   inline void DeleteChildTrees(std::filesystem::path const& aRoot) {
      namespace fs=std::filesystem;
      // Breadth-first discovery also parallelizes enumeration of wide levels.
      // Level order guarantees parents remain until all children are removed.
      std::vector<std::vector<fs::path>> vecLevels(1);
      std::vector<fs::path> vecFiles;
      auto IsTree=[](fs::path const& aPath) {
         DWORD const uAttr=GetFileAttributesW(aPath.c_str());
         if(uAttr==INVALID_FILE_ATTRIBUTES)
            throw std::system_error(static_cast<int>(GetLastError()),std::system_category(),"GetFileAttributesW");
         return (uAttr&FILE_ATTRIBUTE_DIRECTORY)!=0 && (uAttr&FILE_ATTRIBUTE_REPARSE_POINT)==0;
         };
      for(auto const& aEntry:fs::directory_iterator(aRoot)) {
         if(!aEntry.is_directory()) continue;
         if(IsTree(aEntry.path())) vecLevels.front().push_back(aEntry.path());
         else vecFiles.push_back(aEntry.path());
         }
      while(!vecLevels.back().empty()) {
         auto const& vecCurrent=vecLevels.back();
         struct Children { std::vector<fs::path> vecDirs,vecFiles; };
         std::vector<Children> vecChildren(vecCurrent.size());
         ParallelIndices(vecCurrent.size(),[&](std::size_t uI) {
            auto& aChildren=vecChildren[uI];
            for(auto const& aEntry:fs::directory_iterator(vecCurrent[uI])) {
               if(aEntry.is_directory() && IsTree(aEntry.path())) aChildren.vecDirs.push_back(aEntry.path());
               else aChildren.vecFiles.push_back(aEntry.path());
               }
            });
         std::vector<fs::path> vecNext;
         for(auto& aChildren:vecChildren) {
            for(auto& aPath:aChildren.vecDirs) vecNext.push_back(std::move(aPath));
            for(auto& aPath:aChildren.vecFiles) vecFiles.push_back(std::move(aPath));
            }
         if(vecNext.empty()) break;
         vecLevels.push_back(std::move(vecNext));
         }
      auto Remove=[](fs::path const& aPath) {
         if(!fs::remove(aPath)) throw std::runtime_error("Expected entry disappeared: "+aPath.string());
         };
      ParallelIndices(vecFiles.size(),[&](std::size_t uI){Remove(vecFiles[uI]);});
      for(auto aIt=vecLevels.rbegin();aIt!=vecLevels.rend();++aIt)
         ParallelIndices(aIt->size(),[&](std::size_t uI){Remove((*aIt)[uI]);});
      }
#endif
   }
