// SPDX-FileCopyrightText: 2021 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "phasewallpaper.h"

#include <modules/api/utils.h>

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

const QString appearanceProcessId = "org.deepin.dde.appearance";
const QString appearanceDconfJson = "org.deepin.dde.appearance";
const QString allWallpaperUrisKey = "All_Wallpaper_Uris";

PhaseWallPaper::PhaseWallPaper() { }

PhaseWallPaper::~PhaseWallPaper() { }

QString phaseWPType(const QString &index, const QString &strMonitorName)
{
    QString shouldGetWPType = "";
    if (index != "" && strMonitorName != "") {
        shouldGetWPType = "index+monitorName";
    } else if (index != "" && strMonitorName == "") {
        shouldGetWPType = "onlyIndex";
    } else if (index == "" && strMonitorName != "") {
        shouldGetWPType = "onlyMonitor";
    } else {
        return "";
    }

    return shouldGetWPType;
}

void updateWallpaperEntry(QJsonArray &allWallpaperUri, const QString &type, const QString &wpIndexKey,
                          const QString &url, bool toCustom)
{
    bool foundType = false;
    for (QJsonArray::Iterator it1 = allWallpaperUri.begin(); it1 != allWallpaperUri.end(); ++it1) {
        QJsonObject wpTypeObj = it1[0].toObject();
        if (!wpTypeObj.contains("type") || wpTypeObj["type"].toString() != type) {
            continue;
        }

        foundType = true;
        QJsonArray wpInfoArray = wpTypeObj["wallpaperInfo"].toArray();
        bool foundInfo = false;
        for (QJsonArray::Iterator it2 = wpInfoArray.begin(); it2 != wpInfoArray.end();) {
            QJsonObject wpInfoObj = it2[0].toObject();
            if (!wpInfoObj.contains("uri") || !wpInfoObj.contains("wpIndex")) {
                ++it2;
                continue;
            }

            if (wpInfoObj["wpIndex"] == wpIndexKey) {
                foundInfo = true;
                if (url.isEmpty()) {
                    it2 = wpInfoArray.erase(it2);
                    continue;
                }
                wpInfoObj["uri"] = url;
                wpInfoObj["custom"] = toCustom;
                it2[0] = wpInfoObj;
            }
            ++it2;
        }

        if (!foundInfo && !url.isEmpty()) {
            QJsonObject obj = { { "uri", url }, { "wpIndex", wpIndexKey }, { "custom", toCustom } };
            wpInfoArray.append(obj);
        }
        wpTypeObj["wallpaperInfo"] = wpInfoArray;
        it1[0] = wpTypeObj;
    }

    if (!foundType && !url.isEmpty()) {
        QJsonObject obj = { { "uri", url }, { "wpIndex", wpIndexKey }, { "custom", toCustom } };
        QJsonArray array = { obj };
        QJsonObject typeObj = { { "type", type }, { "wallpaperInfo", array } };
        allWallpaperUri.append(typeObj);
    }
}

std::optional<QJsonArray> PhaseWallPaper::setWallpaperUri(const QString &index, const QString &strMonitorName, const QString &uri, bool toCustom)
{
    QString wpIndexKey = generateWpIndexKey(index, strMonitorName);
    QString shouldGetWPType = phaseWPType(index, strMonitorName);
    if (shouldGetWPType == "") {
        qWarning() << QString("set wall paper type error, index [%1] strMonitorName [%2]").arg(index, strMonitorName);
        return std::nullopt;
    }

    QVariant v = DconfigSettings::ConfigValue(appearanceProcessId, appearanceDconfJson, allWallpaperUrisKey, "");
    if (!v.isValid()) {
        return std::nullopt;
    }

    QString url;
    if (!uri.isEmpty())
        url = utils::enCodeURI(uri, "file://");

    QJsonArray allWallpaperUri = v.toJsonArray();
    updateWallpaperEntry(allWallpaperUri, shouldGetWPType, wpIndexKey, url, toCustom);
    if (shouldGetWPType == "index+monitorName") {
        updateWallpaperEntry(allWallpaperUri, "onlyMonitor", strMonitorName, url, toCustom);
    }

    const QVariantList wallpaperConfig = allWallpaperUri.toVariantList();
    if (!DconfigSettings::ConfigSaveValue(appearanceProcessId, appearanceDconfJson, allWallpaperUrisKey, wallpaperConfig)) {
        return std::nullopt;
    }
    utils::writeWallpaperConfig(wallpaperConfig);
    return allWallpaperUri;
}

QString PhaseWallPaper::getWallpaperUri(const QString &index, const QString &strMonitorName)
{
    QString wpIndexKey = generateWpIndexKey(index, strMonitorName);
    QString shouldGetWPType = phaseWPType(index, strMonitorName);
    if (shouldGetWPType == "") {
        qWarning() << QString("set wall paper type error, index [%1] strMonitorName [%2]").arg(index, strMonitorName);
        return QString();
    }

    QVariant v = DconfigSettings::ConfigValue(appearanceProcessId, appearanceDconfJson, allWallpaperUrisKey, "");
    if (!v.isValid()) {
        return QString();
    }

    QJsonArray allWallpaperUri = v.toJsonArray();
    for (auto wallpaper : allWallpaperUri) {
        QJsonObject wpObj = wallpaper.toObject();
        if (!wpObj.contains("type")) {
            continue;
        }

        QString wpType = wpObj["type"].toString();
        if (wpType != shouldGetWPType) {
            continue;
        }

        if (!wpObj.contains("wallpaperInfo")) {
            continue;
        }

        QJsonArray wpInfoArray = wpObj["wallpaperInfo"].toArray();
        for (auto wpInfo : wpInfoArray) {
            QJsonObject obj = wpInfo.toObject();
            if (!obj.contains("uri") || !obj.contains("wpIndex")) {
                continue;
            }

            if (obj["wpIndex"] == wpIndexKey) {
                auto wallpaper = obj["uri"].toString();
                auto wallpaperPath = QUrl(wallpaper).toLocalFile();
                QFile file(wallpaperPath);
                return file.exists() ? wallpaper : QString();
            }
        }
    }

    return QString();
}

// 删除多余工作区的配置，保证新建的工作区壁纸随机
void PhaseWallPaper::resizeWorkspaceCount(int size)
{
    QVariant v = DconfigSettings::ConfigValue(appearanceProcessId, appearanceDconfJson, allWallpaperUrisKey, "");
    if (!v.isValid()) {
        return;
    }

    QJsonArray allWallpaperUri = v.toJsonArray();

    bool bSave = false;
    for (QJsonArray::Iterator it1 = allWallpaperUri.begin(); it1 != allWallpaperUri.end(); ++it1) {
        QJsonObject wpTypeObj = it1[0].toObject();
        if (wpTypeObj["type"].toString() == "onlyMonitor") {
            continue;
        }
        if (!wpTypeObj.contains("wallpaperInfo")) {
            continue;
        }

        QJsonArray wpInfoArray = wpTypeObj["wallpaperInfo"].toArray();
        for (QJsonArray::Iterator it2 = wpInfoArray.begin(); it2 != wpInfoArray.end();) {
            QJsonObject wpInfoObj = it2[0].toObject();
            if (wpInfoObj.contains("wpIndex")) {
                bool ok;
                int index = wpInfoObj["wpIndex"].toString().split("+").first().toInt(&ok);
                if (ok && index > size) {
                    it2 = wpInfoArray.erase(it2);
                    bSave = true;
                    continue;
                }
            }
            ++it2;
        }

        wpTypeObj["wallpaperInfo"] = wpInfoArray;
        it1[0] = wpTypeObj;
    }

    if (bSave) {
        DconfigSettings::ConfigSaveValue(appearanceProcessId, appearanceDconfJson, allWallpaperUrisKey, allWallpaperUri.toVariantList());
    }
}

bool PhaseWallPaper::isCustomWallpaper(const QString &index, const QString &strMonitorName)
{
    QVariant v = DconfigSettings::ConfigValue(appearanceProcessId, appearanceDconfJson, allWallpaperUrisKey, "");
    if (!v.isValid()) {
        return false;
    }

    QJsonArray allWallpaperUri = v.toJsonArray();
    if (!strMonitorName.isEmpty()) {
        for (auto wallpaper : allWallpaperUri) {
            QJsonObject wpObj = wallpaper.toObject();
            if (wpObj["type"].toString() != "onlyMonitor") {
                continue;
            }
            QJsonArray wpInfoArray = wpObj["wallpaperInfo"].toArray();
            for (auto wpInfo : wpInfoArray) {
                QJsonObject obj = wpInfo.toObject();
                if (!obj.contains("uri") || !obj.contains("wpIndex")) {
                    continue;
                }
                if (obj["wpIndex"] != strMonitorName) {
                    continue;
                }
                const QString wallpaper = obj["uri"].toString();
                const QString wallpaperPath = QUrl(wallpaper).toLocalFile();
                if (QFile::exists(wallpaperPath)) {
                    return obj["custom"].toBool();
                }
            }
        }
    }

    QString wpIndexKey = generateWpIndexKey(index, strMonitorName);
    for (auto wallpaper : allWallpaperUri) {
        QJsonObject wpObj = wallpaper.toObject();
        QJsonArray wpInfoArray = wpObj["wallpaperInfo"].toArray();
        for (auto wpInfo : wpInfoArray) {
            QJsonObject obj = wpInfo.toObject();
            if (obj["wpIndex"] == wpIndexKey && obj["custom"].toBool()) {
                return true;
            }
        }
    }
    return false;
}
