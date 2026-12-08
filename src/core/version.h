#pragma once

namespace tdos {

inline constexpr const char* kVersionString = "0.6.0";
inline constexpr const char* kReleasesUrl = "https://github.com/marusako/The-Day-Of-Sagittarius/releases";
// 感想・意見を書く GitHub の Issue の投稿ページ（テンプレート付き）。
inline constexpr const char* kDiscordUrl = "https://discord.gg/QaP6xpSFpN";  // Discord の招待（期限なし・使用回数無制限で作る）
inline constexpr const char* kFeedbackUrl = "https://github.com/marusako/The-Day-Of-Sagittarius/issues/new?template=feedback.yml";

// 版のチャンネル（開発中の alpha と、友達向けの beta）。自動更新の取得先と配布物の名前は
// .github/workflows の配布（build.yml = alpha、release.yml = beta）と合わせる。zip の名前は ASCII にする（GitHub の配布ファイル名は ASCII 以外が置き換えられうる）。
struct ChannelInfo {
    const char* title;          // ゲームの名前（UTF-8）
    const wchar_t* titleW;      // 同じ名前（UTF-16。ウィンドウの題名・ダイアログの題名に使う）
    const char* updateBaseUrl;  // 更新の取得先（build-id.txt・zip・sha256 がここにある）
    const char* zipName;        // 配布物（zip）の名前（ASCII）
    const char* exeName;        // zip の中の実行ファイル（UTF-8。TDOS-α.exe / TDOS-β.exe）
};
inline constexpr ChannelInfo kAlphaChannel = {"TDOS-α版", L"TDOS-α版", "https://github.com/marusako/The-Day-Of-Sagittarius/releases/download/alpha/",
                                              "TDOS-alpha.zip", "TDOS-α.exe"};
inline constexpr ChannelInfo kBetaChannel = {"TDOS-β版", L"TDOS-β版", "https://github.com/marusako/The-Day-Of-Sagittarius/releases/latest/download/",
                                             "TDOS-beta.zip", "TDOS-β.exe"};

// このビルドのチャンネル。CMake の TDOS_CHANNEL=beta で TDOS_CHANNEL_BETA が定義される。
#ifdef TDOS_CHANNEL_BETA
inline constexpr const ChannelInfo& kChannel = kBetaChannel;
#else
inline constexpr const ChannelInfo& kChannel = kAlphaChannel;
#endif

inline constexpr const char* kGameTitle = kChannel.title;
inline constexpr const wchar_t* kGameTitleW = kChannel.titleW;
inline constexpr const char* kUpdateBaseUrl = kChannel.updateBaseUrl;
inline constexpr const char* kUpdateZipName = kChannel.zipName;
inline constexpr const char* kUpdateExeName = kChannel.exeName;

}  // namespace tdos
