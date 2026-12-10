#pragma once

#include <string>
#include <dwrite_3.h>
#include <wrl/client.h>

namespace SVEngine {

/// <summary>Resources/2d/Font/ShipporiMinchoB1 内のフォントをDirectWriteの専用コレクションに読み込みます。</summary>
class FontManager {
public:
	static FontManager* GetInstance();
	bool LoadFromDirectory(const std::wstring& directory);
	IDWriteFontCollection* GetCollection() const { return collection_.Get(); }
	void Finalize();

private:
	FontManager() = default;
	FontManager(const FontManager&) = delete;
	FontManager& operator=(const FontManager&) = delete;
	Microsoft::WRL::ComPtr<IDWriteFontCollection1> collection_;
};

} // namespace SVEngine
