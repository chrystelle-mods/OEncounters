#include "InputSink.h"

#include "Config.h"
#include "Script.h"
#include "Surrender.h"

namespace
{
    // No key acts while a menu is up, the player is riding, or an animation is driving them.
    bool Suppressed()
    {
        auto* ui     = RE::UI::GetSingleton();
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!ui || !player || ui->GameIsPaused() || ui->IsMenuOpen(RE::Console::MENU_NAME) ||
            ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) || player->IsOnMount()) {
            return true;
        }
        bool driven = false;
        return player->GetGraphVariableBool("bAnimationDriven", driven) && driven;
    }

    class KeySink : public RE::BSTEventSink<RE::InputEvent*>
    {
    public:
        static KeySink* GetSingleton()
        {
            static KeySink singleton;
            return &singleton;
        }

        RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event,
                                              RE::BSTEventSource<RE::InputEvent*>*) override
        {
            const auto* cfg = OE::Config::GetSingleton();
            if (!a_event || !cfg->surrenderEnabled) {
                return RE::BSEventNotifyControl::kContinue;
            }
            for (auto* ev = *a_event; ev; ev = ev->next) {
                auto* button = ev->GetDevice() == RE::INPUT_DEVICE::kKeyboard ? ev->AsButtonEvent() : nullptr;
                if (button && button->IsDown() && static_cast<int>(button->GetIDCode()) == cfg->surrenderKey &&
                    !Suppressed()) {
                    OE::Script::OnMain([] { OE::Surrender::OnKey(); });
                }
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };
}

void OE::InputSink::Install()
{
    if (auto* devices = RE::BSInputDeviceManager::GetSingleton()) {
        devices->AddEventSink(KeySink::GetSingleton());
    }
}
