// Motion controls and vibration of the phone itself (accelerometer, gyroscope, vibration motor).
// It is the "Phone" device of the player (input/api/Phone), added next to the on-screen gamepad.
#include "MobileBackend.h"

#include "input/ControllerFactory.h"
#include "input/InputManager.h"
#include "input/api/Phone/PhoneControllerProvider.h"
#include "input/emulated/VPADController.h"

#include <algorithm>
#include <chrono>
#include <thread>

namespace MobileBackend
{
	namespace
	{
		constexpr int kPlayerCount = 1;

		std::shared_ptr<ControllerBase> FindPhone(const std::shared_ptr<EmulatedController>& controller)
		{
			if (!controller)
				return nullptr;
			for (const auto& c : controller->get_controllers())
			{
				if (c->api() == InputAPI::Phone)
					return c;
			}
			return nullptr;
		}

		std::shared_ptr<PhoneControllerProvider> GetProvider()
		{
			auto& manager = InputManager::instance();
			if (!manager.is_api_available(InputAPI::Phone))
				return nullptr;
			return std::dynamic_pointer_cast<PhoneControllerProvider>(manager.get_api_provider(InputAPI::Phone));
		}

		// the Phone device of the player, added (with everything off) when it is missing
		std::shared_ptr<ControllerBase> EnsurePhone(int player, std::string& error)
		{
			auto provider = GetProvider();
			if (!provider || (!provider->has_motion() && !provider->has_rumble()))
			{
				error = "no motion sensor or vibration motor found on this phone";
				return nullptr;
			}
			auto& manager = InputManager::instance();
			auto controller = manager.get_controller((size_t)player);
			if (!controller)
			{
				controller = manager.set_controller((size_t)player, EmulatedController::VPAD);
				if (!controller)
				{
					error = "can't create the emulated controller";
					return nullptr;
				}
			}
			if (auto phone = FindPhone(controller))
				return phone;
			auto phone = ControllerFactory::CreateController(InputAPI::Phone, "phone", "Phone");
			if (!phone)
			{
				error = "phone device not available";
				return nullptr;
			}
			controller->add_controller(phone);
			phone->connect();
			return phone;
		}

		void SaveOrDrop(int player, const std::shared_ptr<ControllerBase>& phone)
		{
			auto& manager = InputManager::instance();
			auto controller = manager.get_controller((size_t)player);
			if (controller && phone)
			{
				const auto settings = phone->get_settings();
				if (!settings.motion && settings.rumble <= 0.0f)
					controller->remove_controller(phone); // nothing left to do, keep the profile clean
			}
			manager.save((size_t)player);
		}
	} // namespace

	PhoneInputState GetPhoneInput(int player)
	{
		PhoneInputState state;
		auto provider = GetProvider();
		if (provider)
		{
			state.hasMotion = provider->has_motion();
			state.hasRumble = provider->has_rumble();
			state.description = provider->description();
		}
		if (player < 0 || player >= kPlayerCount)
			return state;
		if (auto phone = FindPhone(InputManager::instance().get_controller((size_t)player)))
		{
			const auto settings = phone->get_settings();
			state.motionEnabled = settings.motion;
			state.rumbleEnabled = settings.rumble > 0.0f;
			state.rumbleStrength = settings.rumble > 0.0f ? settings.rumble : 1.0f;
		}
		return state;
	}

	bool SetPhoneMotionEnabled(int player, bool enabled, std::string& errorOut)
	{
		if (player < 0 || player >= kPlayerCount)
		{
			errorOut = "invalid player";
			return false;
		}
		if (!enabled && !FindPhone(InputManager::instance().get_controller((size_t)player)))
			return true;
		auto provider = GetProvider();
		if (enabled && (!provider || !provider->has_motion()))
		{
			errorOut = "no accelerometer or gyroscope found on this phone";
			return false;
		}
		auto phone = EnsurePhone(player, errorOut);
		if (!phone)
			return !enabled;
		phone->set_use_motion(enabled);
		SaveOrDrop(player, phone);
		return true;
	}

	bool SetPhoneRumbleEnabled(int player, bool enabled, float strength, std::string& errorOut)
	{
		if (player < 0 || player >= kPlayerCount)
		{
			errorOut = "invalid player";
			return false;
		}
		if (!enabled && !FindPhone(InputManager::instance().get_controller((size_t)player)))
			return true;
		auto provider = GetProvider();
		if (enabled && (!provider || !provider->has_rumble()))
		{
			errorOut = "no vibration motor found on this phone (see the log for the devices that were tried)";
			return false;
		}
		auto phone = EnsurePhone(player, errorOut);
		if (!phone)
			return !enabled;
		phone->set_rumble(enabled ? std::clamp(strength, 0.1f, 1.0f) : 0.0f);
		SaveOrDrop(player, phone);
		return true;
	}

	void TestPhoneVibration(float strength)
	{
		auto provider = GetProvider();
		if (!provider || !provider->has_rumble())
			return;
		std::thread([provider, strength]()
		{
			provider->start_rumble(std::clamp(strength, 0.1f, 1.0f));
			std::this_thread::sleep_for(std::chrono::milliseconds(400));
			provider->stop_rumble();
		}).detach();
	}
} // namespace MobileBackend
