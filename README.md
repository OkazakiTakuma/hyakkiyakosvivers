[![DebugBuild](https://github.com/OkazakiTakuma/CG2_DirectX/actions/workflows/DebugBuild.yml/badge.svg)](https://github.com/OkazakiTakuma/CG2_DirectX/actions/workflows/DebugBuild.yml)
[![DevelopmentBuild](https://github.com/OkazakiTakuma/CG2_DirectX/actions/workflows/DevelopmentBuild.yml/badge.svg)](https://github.com/OkazakiTakuma/CG2_DirectX/actions/workflows/DevelopmentBuild.yml)
[![ReleaseBuild](https://github.com/OkazakiTakuma/CG2_DirectX/actions/workflows/ReleaseBuild.yml/badge.svg)](https://github.com/OkazakiTakuma/CG2_DirectX/actions/workflows/ReleaseBuild.yml)

## Windows の初回セットアップ

Python 3、Git for Windows、Visual Studio 2026 または同バージョンの Build Tools を用意します。Visual Studio Installer で「C++ によるデスクトップ開発」と Windows SDK を選択してください。

エクスプローラーで `setup.cmd` をダブルクリックしてください。Python と Git の動作、同梱ライブラリ、ビルドツールを確認したあと、Debug x64 をビルドします。MSBuild が DirectXTex・ImGui をビルドし、Assimp・nlohmann/json の同梱ファイルを使用して、Windows SDK から必要な DLL を出力先へコピーします。Python パッケージの追加インストールは不要です。

ビルド結果は `generated/Outputs/Debug` に出力されます。端末から実行して終了時の一時停止を省略する場合は `setup.cmd --no-pause` を使ってください。
