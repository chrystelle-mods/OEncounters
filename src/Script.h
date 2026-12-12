#pragma once

namespace OE::Script
{
    // Fire-and-forget call to a global Papyrus function.
    template <class... Args>
    void Call(const char* a_script, const char* a_fn, Args... a_args)
    {
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!vm) {
            return;
        }
        auto* args = RE::MakeFunctionArguments(std::move(a_args)...);
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
        vm->DispatchStaticCall(a_script, a_fn, args, callback);
        delete args;
    }

    template <class F>
    void OnMain(F&& a_fn)
    {
        if (auto* task = SKSE::GetTaskInterface()) {
            task->AddTask(std::forward<F>(a_fn));
        }
    }
}
