#pragma once

#include "input/api/ControllerProvider.h"
#include "input/api/Phone/PhoneHardware.h"
#include "input/motion/MotionHandler.h"

#include <atomic>
#include <mutex>
#include <thread>

#ifndef HAS_PHONE
#define HAS_PHONE 1
#endif

// The accelerometer, the gyroscope and the vibration motor of the phone Cemu runs on, as one controller.
// It has no buttons: add it next to the on-screen gamepad to get motion controls and the rumble of the GamePad.
class PhoneControllerProvider : public ControllerProviderBase
{
	friend class PhoneController;

public:
	inline static InputAPI::Type kAPIType = InputAPI::Phone;
	InputAPI::Type api() const override { return kAPIType; }

	PhoneControllerProvider();
	~PhoneControllerProvider() override;

	std::vector<std::shared_ptr<ControllerBase>> get_controllers() override;

	bool has_motion();
	bool has_rumble();
	// what was found (or not), for logs and settings pages
	std::string description();

	MotionSample get_motion_sample();
	void start_rumble(float strength);
	void stop_rumble();

private:
	void probe();
	void ensure_motion_thread();
	void motion_thread();

	std::once_flag m_probe_once;
	PhoneHw::Imu m_imu;
	bool m_imu_available = false;
	std::string m_imu_description;
	PhoneHw::Haptics m_haptics;

	std::mutex m_motion_mutex;
	WiiUMotionHandler m_motion_handler;
	MotionSample m_sample;

	std::mutex m_thread_mutex;
	std::thread m_thread;
	std::atomic_bool m_running{false};
	std::atomic_bool m_shutdown{false};
	std::atomic<unsigned> m_request_count{0}; // reads of the motion by the game, for PHONE_MOTION_DEBUG
	std::atomic<std::chrono::steady_clock::rep> m_last_request{0};
};
