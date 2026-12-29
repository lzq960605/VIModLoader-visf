#pragma once

namespace vp {

enum class SoundWay { Play, Note, Off };
bool soundout_start(SoundWay way);
void soundout_frame();

}
