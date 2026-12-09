#pragma once

#include "input/api/Controller.h"
#include "input/api/Phone/PhoneControllerProvider.h"

class PhoneController : public Controller<PhoneControllerProvider>
{
public:
	PhoneController();

	std::string_view api_name() const override
	{
		static_assert(to_string(InputAPI::Phone) == "PhoneController");
		return to_string(InputAPI::Phone);
	}
	InputAPI::Type api() const override { return InputAPI::Phone; }

	bool is_connected() override { return m_provider->has_motion() || m_provider->has_rumble(); }
	bool has_axis() const override { return false; }

	bool has_motion() override { return m_provider->has_motion(); }
	MotionSample get_motion_sample() override { return m_provider->get_motion_sample(); }

	bool has_rumble() override { return m_provider->has_rumble(); }
	void start_rumble() override;
	void stop_rumble() override;

protected:
	ControllerState raw_state() override { return {}; }
};
