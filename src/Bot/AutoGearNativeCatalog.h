/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOGEAR_NATIVE_CATALOG_H
#define PLAYERBOTS_AUTOGEAR_NATIVE_CATALOG_H

#include <memory>
#include <vector>

#include "AutoGearCatalogPublisher.h"

struct CatalogAcquisition;
struct CatalogPlacements;
struct CatalogStartupSources;

namespace PlayerbotsAutoGearCatalog
{
struct NativeCatalogEvidence
{
    std::shared_ptr<CatalogStartupSources const> startup;
    std::shared_ptr<CatalogPlacements const> placement;
    std::shared_ptr<CatalogAcquisition const> acquisition;
    std::vector<CatalogProblem> problems;
};

// These owned copies are diagnostics. Core #297 has no generation covering all three inputs.
[[nodiscard]] NativeCatalogEvidence CaptureNativeCatalogEvidence();
[[nodiscard]] CatalogSource MakeNativeCatalogSource();
}  // namespace PlayerbotsAutoGearCatalog

#endif
