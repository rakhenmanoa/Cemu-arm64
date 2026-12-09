#pragma once

#include <cmath>

// Conversion of the sensors of a phone to the frame expected by WiiUMotionHandler (the one DSU data ends up in).
//
// Input, in the frame of the screen as the IIO subsystem reports it: x to the right, y to the top, z out of the screen,
// acceleration in m/s^2 (reads +9.8 on z when the phone lies flat, screen up), angular rate in rad/s.
//
// The conversion was found by replaying the VPAD attitude matrices captured on a real Wii U GamePad (comment at the end
// of MotionSample.h): turn right 90/180 degrees, tilt up 90, stand on the top side, lean left/right 45, flip over.
// Within a few hundredths the replayed matrices are the captured ones.
namespace PhoneHw
{
	// quarterTurns: rotation of the game image on the screen as WindowSystem reports it (0, 90 = clockwise, 270)
	inline void toMotionHandlerFrame(int rotationDegrees, const double acc[3], const double gyro[3],
	                                 float accOut[3], float gyroOut[3])
	{
		constexpr double kGravity = 9.80665;

		// the "up" and "right" of the game image, expressed in the frame of the phone
		auto toGame = [rotationDegrees](const double v[3], double out[3])
		{
			switch (rotationDegrees)
			{
			case 90:
				out[0] = -v[1];
				out[1] = v[0];
				break;
			case 270:
				out[0] = v[1];
				out[1] = -v[0];
				break;
			case 180:
				out[0] = -v[0];
				out[1] = -v[1];
				break;
			default:
				out[0] = v[0];
				out[1] = v[1];
				break;
			}
			out[2] = v[2];
		};

		double a[3], g[3];
		toGame(acc, a);
		toGame(gyro, g);

		accOut[0] = (float)(-a[0] / kGravity);
		accOut[1] = (float)(a[2] / kGravity);
		accOut[2] = (float)(-a[1] / kGravity);

		gyroOut[0] = (float)g[0];
		gyroOut[1] = (float)(-g[2]);
		gyroOut[2] = (float)g[1];
	}

	// Same input, but the way the Android port of Cemu (SSimco) hands the phone sensors to the handler: the axes of the
	// phone are used as they are (after the rotation of the game image), only the signs change. A phone held upright,
	// screen toward the player, rests like a GamePad lying flat. It is known to work in games, so it is the default;
	// PHONE_MOTION_FRAME=gamepad selects toMotionHandlerFrame() above (phone lying flat = GamePad lying flat).
	inline void toMotionHandlerFrameAndroid(int rotationDegrees, const double acc[3], const double gyro[3],
	                                        float accOut[3], float gyroOut[3])
	{
		constexpr double kGravity = 9.80665;
		auto toGame = [rotationDegrees](const double v[3], double out[3])
		{
			switch (rotationDegrees)
			{
			case 90: out[0] = -v[1]; out[1] = v[0]; break;
			case 270: out[0] = v[1]; out[1] = -v[0]; break;
			case 180: out[0] = -v[0]; out[1] = -v[1]; break;
			default: out[0] = v[0]; out[1] = v[1]; break;
			}
			out[2] = v[2];
		};
		double a[3], g[3];
		toGame(acc, a);
		toGame(gyro, g);
		accOut[0] = (float)(-a[0] / kGravity);
		accOut[1] = (float)(a[1] / kGravity);
		accOut[2] = (float)(a[2] / kGravity);
		gyroOut[0] = (float)g[0];
		gyroOut[1] = (float)(-g[1]);
		gyroOut[2] = (float)(-g[2]);
	}
} // namespace PhoneHw
