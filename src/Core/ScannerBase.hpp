#pragma once

#include <functional>
#include <map>
#include <string>
#include <string_view>

#include "Common.h"
#include "UrlQuery.hpp"

class ScannerBase
{
public:
    GameType gameType{ GameType::UNKNOW };
    std::string_view scanUrl{};
    std::string_view confirmUrl{};
    std::string lastTicket;
    std::string lastQrCode;
    std::string uid;
    std::string gameToken{};
    std::string mid{};

    std::map<std::string_view, std::function<void()>> setGameTypeByBizKey{
        { "bh3_cn", [this]() {
             gameType = GameType::Honkai3;
             scanUrl = mhy_bh3_qrcode_scan;
             confirmUrl = mhy_bh3_qrcode_confirm;
         } },
        { "hk4e_cn", [this]() {
             gameType = GameType::Genshin;
             scanUrl = mhy_hk4e_qrcode_scan;
             confirmUrl = mhy_hk4e_qrcode_confirm;
         } },
        { "hkrpg_cn", [this]() {
             gameType = GameType::HonkaiStarRail;
             scanUrl = mhy_hkrpg_qrcode_scan;
             confirmUrl = mhy_hkrpg_qrcode_confirm;
         } },
        { "nap_cn", [this]() {
             gameType = GameType::ZenlessZoneZero;
             scanUrl = mhy_nap_cn_qrcode_scan;
             confirmUrl = mhy_nap_cn_qrcode_confirm;
         } },
    };

    [[nodiscard]] bool setGameTypeByAppId(const std::string_view appId)
    {
        if (appId == "1")
        {
            setGameTypeByBizKey["bh3_cn"]();
            return true;
        }
        if (appId == "4")
        {
            setGameTypeByBizKey["hk4e_cn"]();
            return true;
        }
        if (appId == "8")
        {
            setGameTypeByBizKey["hkrpg_cn"]();
            return true;
        }
        if (appId == "12")
        {
            setGameTypeByBizKey["nap_cn"]();
            return true;
        }
        return false;
    }

    [[nodiscard]] bool parseOfficialQRCode(const std::string_view qrCode, std::string& ticket)
    {
        ticket = GetUrlQueryParam(qrCode, "ticket");
        if (ticket.empty())
        {
            ticket = GetUrlQueryParam(qrCode, "tk");
        }
        if (ticket.empty())
        {
            return false;
        }

        std::string bizKey{ GetUrlQueryParam(qrCode, "biz_key") };
        if (bizKey.empty())
        {
            bizKey = GetUrlQueryParam(qrCode, "game_biz");
        }
        if (auto it = setGameTypeByBizKey.find(bizKey); it != setGameTypeByBizKey.end())
        {
            it->second();
            return true;
        }

        return setGameTypeByAppId(GetUrlQueryParam(qrCode, "app_id"));
    }
};
