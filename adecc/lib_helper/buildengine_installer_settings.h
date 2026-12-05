// SPDX-FileCopyrightText: 2026 adecc Systemhaus GmbH
// SPDX-License-Identifier: LicenseRef-PolyForm-Noncommercial-1.0.0
#pragma once

#include <Windows.h>
#include <pugixml.hpp>

#include <filesystem>
#include <stdexcept>
#include <string>

namespace adecc::buildengine::installer {

/**
\brief Persisted user-selected paths shared by the online selector and installer.
\details Settings describe UI state only. They are never used as trusted ZIP
   metadata or to bypass installer path and checksum validation.
*/
struct InstallerSettings final {
   std::filesystem::path theArchive;
   std::filesystem::path theWorkspace;
   std::filesystem::path theConsumerProject;
   std::filesystem::path theThirdParty;
   std::filesystem::path theRelease;
   std::filesystem::path theDebug;
   std::string strServer{"http://localhost:8765"};
   std::string strConfiguration{"Release"};
};

/**
\brief Returns the per-user installer settings path.
\details Uses LOCALAPPDATA, never the executable or current project directory.
\returns A path inside the user's local application data.
\throw std::runtime_error If local application data cannot be located.
*/
[[nodiscard]] inline std::filesystem::path InstallerSettingsPath() {
   DWORD const uSize=::GetEnvironmentVariableW(L"LOCALAPPDATA",nullptr,0U);
   if(uSize<2U || uSize>32768U)
      throw std::runtime_error{"LOCALAPPDATA is unavailable"};
   std::wstring strPath(uSize,L'\0');
   DWORD const uRead=::GetEnvironmentVariableW(L"LOCALAPPDATA",
      strPath.data(),uSize);
   if(uRead==0U || uRead>=uSize)
      throw std::runtime_error{"Cannot resolve LOCALAPPDATA"};
   strPath.resize(uRead);
   return std::filesystem::path{strPath}/L"adecc"/L"BuildEngine"/
      L"installer-settings.xml";
}

/**
\brief Restores saved UI choices without creating any referenced directories.
\details A nonexistent settings file is treated as first run. Corrupt XML
   produces a diagnostic rather than silently resetting the user's settings.
\param theFile XML settings path.
\returns Previously stored values, or defaults on the first run.
\throw std::runtime_error On corrupt XML.
*/
[[nodiscard]] inline InstallerSettings LoadInstallerSettings(
   std::filesystem::path const& theFile=InstallerSettingsPath()) {
   InstallerSettings theSettings;
   if(!std::filesystem::exists(theFile)) return theSettings;
   pugi::xml_document theDocument;
   if(!theDocument.load_file(theFile.c_str()))
      throw std::runtime_error{"Cannot parse BuildEngine installer settings"};
   auto theRoot=theDocument.child("buildEngineInstallerSettings");
   if(!theRoot || theRoot.attribute("schemaVersion").as_int()!=1)
      throw std::runtime_error{"Unsupported BuildEngine installer settings"};
   auto const fnPath=[&](char const* szName) {
      return std::filesystem::u8path(
         std::string{theRoot.attribute(szName).value()});
   };
   theSettings.theArchive=fnPath("archive");
   theSettings.theWorkspace=fnPath("workspace");
   theSettings.theConsumerProject=fnPath("consumerProject");
   theSettings.theThirdParty=fnPath("thirdParty");
   theSettings.theRelease=fnPath("release");
   theSettings.theDebug=fnPath("debug");
   if(auto theServer=theRoot.attribute("server");theServer)
      theSettings.strServer=theServer.value();
   if(auto theConfiguration=theRoot.attribute("configuration");theConfiguration)
      theSettings.strConfiguration=theConfiguration.value();
   return theSettings;
}

/**
\brief Atomically persists the current UI choices to a per-user XML file.
\details A process interruption cannot replace an existing valid XML with
   a partially written document. No password or authentication token is saved.
\param theSettings Snapshot of current form values.
\param theFile Destination XML settings path.
\returns Nothing.
\throw std::exception On invalid paths or I/O errors.
*/
inline void SaveInstallerSettings(InstallerSettings const& theSettings,
   std::filesystem::path const& theFile=InstallerSettingsPath()) {
   std::filesystem::create_directories(theFile.parent_path());
   pugi::xml_document theDocument;
   auto theRoot=theDocument.append_child("buildEngineInstallerSettings");
   theRoot.append_attribute("schemaVersion")=1;
   auto const fnPath=[&](char const* szName,
      std::filesystem::path const& thePath) {
      auto const strPath=thePath.generic_u8string();
      std::string const strUtf8{
         reinterpret_cast<char const*>(strPath.data()),strPath.size()};
      theRoot.append_attribute(szName).set_value(strUtf8.c_str());
   };
   fnPath("archive",theSettings.theArchive);
   fnPath("workspace",theSettings.theWorkspace);
   fnPath("consumerProject",theSettings.theConsumerProject);
   fnPath("thirdParty",theSettings.theThirdParty);
   fnPath("release",theSettings.theRelease);
   fnPath("debug",theSettings.theDebug);
   theRoot.append_attribute("server")=theSettings.strServer.c_str();
   theRoot.append_attribute("configuration")=theSettings.strConfiguration.c_str();
   std::filesystem::path theTemporary=theFile;
   theTemporary+=L".building";
   if(!theDocument.save_file(theTemporary.c_str(),"   ",
      pugi::format_default,pugi::encoding_utf8))
      throw std::runtime_error{"Cannot write installer settings XML"};
   if(!::MoveFileExW(theTemporary.c_str(),theFile.c_str(),
      MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
      throw std::runtime_error{"Cannot publish installer settings XML"};
}

} // namespace adecc::buildengine::installer
