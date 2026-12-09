#include "input/api/Phone/PhoneControllerProvider.h"
#include "input/api/Phone/PhoneController.h"
#include "input/api/Phone/PhoneMotionMath.h"

#include "WindowSystem.h"

namespace
{
	constexpr auto kPollInterval = std::chrono::milliseconds(8); // about 120 Hz
	constexpr auto kIdleTimeout = std::chrono::seconds(3);       // the sensors stop when nobody reads the motion

	std::chrono::steady_clock::rep now_ticks()
	{
		return std::chrono::steady_clock::now().time_since_epoch().count();
	}
} // namespace

PhoneControllerProvider::PhoneControllerProvider()
{
	m_sample = m_motion_handler.getMotionSample();
}

PhoneControllerProvider::~PhoneControllerProvider()
{
	m_shutdown = true;
	if (m_thread.joinable())
		m_thread.join();
}

void PhoneControllerProvider::probe()
{
	std::call_once(m_probe_once, [this]()
	{
		m_imu.open();
		m_haptics.open();
		cemuLog_log(LogType::Force, "Phone input: {}", m_imu.description());
		cemuLog_log(LogType::Force, "Phone input: {}", m_haptics.description());
	});
}

std::vector<std::shared_ptr<ControllerBase>> PhoneControllerProvider::get_controllers()
{
	std::vector<std::shared_ptr<ControllerBase>> result;
	if (has_motion() || has_rumble())
		result.emplace_back(std::make_shared<PhoneController>());
	return result;
}

bool PhoneControllerProvider::has_motion()
{
	probe();
	return m_imu.isOpen();
}

bool PhoneControllerProvider::has_rumble()
{
	probe();
	return m_haptics.isOpen();
}

std::string PhoneControllerProvider::description()
{
	probe();
	return m_imu.description() + "\n" + m_haptics.description();
}

MotionSample PhoneControllerProvider::get_motion_sample()
{
	if (!has_motion())
		return {};
	m_last_request = now_ticks();
	ensure_motion_thread();
	std::lock_guard lock(m_motion_mutex);
	return m_sample;
}

void PhoneControllerProvider::ensure_motion_thread()
{
	if (m_running)
		return;
	std::lock_guard lock(m_thread_mutex);
	if (m_running)
		return;
	if (m_thread.joinable())
		m_thread.join(); // the previous run ended because nobody asked for motion
	m_running = true;
	m_thread = std::thread(&PhoneControllerProvider::motion_thread, this);
}

void PhoneControllerProvider::motion_thread()
{
	using clock = std::chrono::steady_clock;
	auto previous = clock::now() - kPollInterval;
	auto next = clock::now();
	while (!m_shutdown)
	{
		const auto now = clock::now();
		if (now.time_since_epoch().count() - m_last_request.load() > std::chrono::duration_cast<clock::duration>(kIdleTimeout).count())
			break;

		double acc[3], gyro[3];
		if (m_imu.read(acc, gyro))
		{
			const float dt = std::chrono::duration<float>(now - previous).count();
			previous = now;

			float accHandler[3], gyroHandler[3];
			PhoneHw::toMotionHandlerFrame(WindowSystem::GetWindowInfo().rotation.load(), acc, gyro, accHandler, gyroHandler);

			std::lock_guard lock(m_motion_mutex);
			m_motion_handler.processMotionSample(dt, gyroHandler[0], gyroHandler[1], gyroHandler[2],
			                                     accHandler[0], accHandler[1], accHandler[2]);
			m_sample = m_motion_handler.getMotionSample();
		}

		next += kPollInterval;
		if (next < clock::now())
			next = clock::now(); // late: don't try to catch up
		std::this_thread::sleep_until(next);
	}
	m_running = false;
}

void PhoneControllerProvider::start_rumble(float strength)
{
	if (has_rumble())
		m_haptics.start(strength);
}

void PhoneControllerProvider::stop_rumble()
{
	if (has_rumble())
		m_haptics.stop();
}
