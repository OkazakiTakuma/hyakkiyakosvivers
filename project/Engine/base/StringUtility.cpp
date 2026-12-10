#include <cstdint>
#include "StringUtility.h"

namespace SVEngine {

namespace stringUtility{
std::string ConvertString(const std::wstring& wstr) {
	if (wstr.empty())
		return {};

	int32_t sizeNeeded = WideCharToMultiByte(CP_UTF8, 0, wstr.data(), (int32_t)wstr.size(), nullptr, 0, nullptr, nullptr);
	std::string result(sizeNeeded, 0);
	WideCharToMultiByte(CP_UTF8, 0, wstr.data(), (int32_t)wstr.size(), result.data(), sizeNeeded, nullptr, nullptr);
	return result;
}

std::wstring ConvertString(const std::string& str) {
	if (str.empty())
		return {};
	int32_t sizeNeeded = MultiByteToWideChar(CP_UTF8, 0, str.data(), (int32_t)str.size(), nullptr, 0);
	std::wstring result(sizeNeeded, 0);
	MultiByteToWideChar(CP_UTF8, 0, str.data(), (int32_t)str.size(), result.data(), sizeNeeded);
	return result;
}

std::filesystem::path Utf8ToPath(const std::string_view& utf8Path) {
	return std::filesystem::path(ConvertString(std::string(utf8Path)));
}

std::string PathToUtf8(const std::filesystem::path& path) {
	return ConvertString(path.generic_wstring());
}
}

} // namespace SVEngine
