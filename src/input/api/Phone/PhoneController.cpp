#include "input/api/Phone/PhoneController.h"

PhoneController::PhoneController()
	: base_type("phone", "Phone (motion and vibration)")
{
}

void PhoneController::start_rumble()
{
	// the strength is the "rumble" setting of the controller (0 = off)
	const float strength = get_settings().rumble;
	if (strength > 0.0f)
		m_provider->start_rumble(strength);
}

void PhoneController::stop_rumble()
{
	m_provider->stop_rumble();
}
