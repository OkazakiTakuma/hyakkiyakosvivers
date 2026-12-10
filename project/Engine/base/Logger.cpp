#include "Logger.h"
namespace SVEngine {

namespace logger {

/// <summary>Visual Studioのデバッグ出力へメッセージを送ります。</summary>
void Log(const std::string& message) { OutputDebugStringA(message.c_str()); }

} // 名前空間 Logger

} // namespace SVEngine
