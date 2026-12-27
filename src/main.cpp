#include "AnimusLink.h"
#include "Config.h"
#include "Courtship.h"
#include "Offscreen.h"
#include "PregnancyMods.h"
#include "Drugged.h"
#include "DrunkApproach.h"
#include "ForcedScenes.h"
#include "Hooks.h"
#include "HubIdle.h"
#include "InputSink.h"
#include "JailTavern.h"
#include "ModEvents.h"
#include "OStimBridge.h"
#include "Papyrus.h"
#include "SkyrimNetLink.h"
#include "Strings.h"
#include "Surrender.h"
#include "UI.h"

namespace
{
    constexpr std::uint32_t kUniqueID = 'OENC';
    constexpr std::uint32_t kRecord   = 'STAT';
    constexpr std::uint32_t kVersion  = 2;

    bool g_surrenderOnLoad = false;

    void InitializeLogging()
    {
        auto path = SKSE::log::log_directory();
        if (!path) {
            SKSE::stl::report_and_fail("OEncounters: unable to find the SKSE log folder."sv);
        }
        *path /= "OEncounters.log";
        auto log = std::make_shared<spdlog::logger>(
            "Global", std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true));
        log->set_level(spdlog::level::info);
        log->flush_on(spdlog::level::info);
        spdlog::set_default_logger(std::move(log));
        spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
    }

    void OnSave(SKSE::SerializationInterface* a_intfc)
    {
        if (a_intfc->OpenRecord(kRecord, kVersion)) {
            a_intfc->WriteRecordData(static_cast<std::uint8_t>(OE::Surrender::IsBusy()));
            OE::DrunkApproach::Save(a_intfc);
        }
        OE::Courtship::Save(a_intfc);
        OE::Offscreen::Save(a_intfc);
    }

    void OnLoad(SKSE::SerializationInterface* a_intfc)
    {
        std::uint32_t type = 0, version = 0, length = 0;
        while (a_intfc->GetNextRecordInfo(type, version, length)) {
            if (type == kRecord && version == kVersion) {
                std::uint8_t surrender = 0;
                a_intfc->ReadRecordData(surrender);
                g_surrenderOnLoad = surrender != 0;
                OE::DrunkApproach::Load(a_intfc);
            } else if (type == OE::Courtship::kRecord && version == OE::Courtship::kVersion) {
                OE::Courtship::Load(a_intfc);
            } else if (type == OE::Offscreen::kRecord && version == OE::Offscreen::kVersion) {
                OE::Offscreen::Load(a_intfc);
            }
        }
    }

    void OnRevert(SKSE::SerializationInterface*)
    {
        g_surrenderOnLoad = OE::Surrender::IsBusy();
        OE::Surrender::Reset();
        OE::DrunkApproach::Revert();
        OE::Courtship::Revert();
        OE::HubIdle::Clear();
        OE::Offscreen::Revert();
        OE::PregnancyMods::Revert();
    }

    void OnMessage(SKSE::MessagingInterface::Message* a_msg)
    {
        switch (a_msg->type) {
        case SKSE::MessagingInterface::kPostLoad:
            OE::AnimusLink::Init();
            OE::OStimBridge::Init();
            OE::Hooks::Install();
            break;
        case SKSE::MessagingInterface::kDataLoaded:
            OE::Strings::Load();
            OE::Config::GetSingleton()->Detect();
            OE::Config::GetSingleton()->Load();
            OE::JailTavern::InstallSink();
            OE::InputSink::Install();
            OE::ModEvents::Install();
            OE::HubIdle::Detect();
            OE::ForcedScenes::BuildAsync();
            OE::SkyrimNet::Connect();
            OE::Courtship::Install();
            OE::UI::Register();  // after SkyrimNet: its tabs only show when it is there
            break;
        case SKSE::MessagingInterface::kPostLoadGame:
        case SKSE::MessagingInterface::kNewGame:
            OE::Surrender::OnLoad(g_surrenderOnLoad);
            g_surrenderOnLoad = false;
            OE::DrunkApproach::OnLoad();
            OE::JailTavern::OnLoad();
            OE::Drugged::OnLoad();
            OE::SkyrimNet::OnGameLoad();
            break;
        default:
            break;
        }
    }
}

extern "C" DLLEXPORT constinit auto SKSEPlugin_Version = []() {
    SKSE::PluginVersionData v;
    v.PluginVersion(REL::Version("1.0.0.0"sv));
    v.PluginName("OEncounters");
    v.UsesAddressLibrary();
    v.UsesNoStructs();
    return v;
}();

extern "C" DLLEXPORT bool SKSEPlugin_Query(const SKSE::QueryInterface*, SKSE::PluginInfo* a_info)
{
    a_info->infoVersion = SKSE::PluginInfo::kVersion;
    a_info->name        = "OEncounters";
    a_info->version     = 0x00010000;
    return true;
}

extern "C" DLLEXPORT bool SKSEPlugin_Load(const SKSE::LoadInterface* a_skse)
{
    InitializeLogging();
    SKSE::Init(a_skse);
    if (!SKSE::GetMessagingInterface()->RegisterListener(OnMessage)) {
        return false;
    }
    SKSE::GetPapyrusInterface()->Register(OE::Papyrus::Bind);
    auto* serial = SKSE::GetSerializationInterface();
    serial->SetUniqueID(kUniqueID);
    serial->SetSaveCallback(OnSave);
    serial->SetLoadCallback(OnLoad);
    serial->SetRevertCallback(OnRevert);
    logger::info("OEncounters loaded.");
    return true;
}
