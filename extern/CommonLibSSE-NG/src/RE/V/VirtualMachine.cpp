#include "RE/V/VirtualMachine.h"

#include "RE/S/SkyrimVM.h"

namespace RE
{
	namespace BSScript
	{
		namespace Internal
		{
			VirtualMachine* VirtualMachine::GetSingleton()
			{
				auto vm = SkyrimVM::GetSingleton();
				if (!vm) {
					return nullptr;
				}
				// Skyrim 1.7.99 inserted 0x10 bytes into SkyrimVM before impl, which moved it from 0x200 to 0x210.
				if (!REL::Module::IsVR() && REL::Module::get().version() >= REL::Version(1, 7, 99, 0)) {
					const auto& impl = *reinterpret_cast<const BSTSmartPointer<IVirtualMachine>*>(reinterpret_cast<std::uintptr_t>(vm) + 0x210);
					return static_cast<VirtualMachine*>(impl.get());
				}
				return static_cast<VirtualMachine*>(vm->impl.get());
			}
		}
	}
}
