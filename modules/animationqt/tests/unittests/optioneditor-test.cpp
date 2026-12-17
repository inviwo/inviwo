/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2026 Inviwo Foundation
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this
 * list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 * this list of conditions and the following disclaimer in the documentation
 * and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR
 * ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
 * ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 * SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 *********************************************************************************/

#ifdef _MSC_VER
#pragma comment(linker, "/SUBSYSTEM:CONSOLE")
#endif

#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/properties/optionproperty.h>
#include <inviwo/core/util/consolelogger.h>
#include <inviwo/core/util/logcentral.h>
#include <inviwo/testutil/configurablegtesteventlistener.h>
#include <modules/animation/animationmanager.h>
#include <modules/animation/datastructures/optiontrack.h>
#include <modules/animationqt/sequenceeditor/propertysequenceeditor.h>

#include <warn/push>
#include <warn/ignore/all>
#include <gtest/gtest.h>
#include <warn/pop>

#include <memory>

#include <QApplication>
#include <QComboBox>

namespace inviwo::animation {

TEST(OptionEditorTests, EditKeyframeWithoutChangingProperty) {
    InviwoApplication app;
    AnimationManager manager{&app};
    OptionPropertyInt property{
        "option", "Option", {{"a", "A", 10}, {"b", "B", 20}, {"c", "C", 30}}, 0};
    OptionTrack track{&property, nullptr};
    auto* key = track.addKeyFrameUsingPropertyValue(Seconds{1.0});
    ASSERT_NE(key, nullptr);
    key->setSelected(true);

    const PropertySequenceEditor editor{track[0], track, manager, nullptr};
    const auto combos = editor.findChildren<QComboBox*>();
    ASSERT_EQ(combos.size(), 1);
    EXPECT_EQ(combos[0]->currentIndex(), 0);
    combos[0]->setCurrentIndex(2);
    EXPECT_EQ(key->getIndex(), 2u);
    EXPECT_EQ(property.getSelectedIndex(), 0u);

    track(Seconds{0.0}, Seconds{1.0}, AnimationState::Playing);
    EXPECT_EQ(property.getSelectedIndex(), 2u);
}

}  // namespace inviwo::animation

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication qt{argc, argv};
    inviwo::LogCentral::init();
    const auto logger = std::make_shared<inviwo::ConsoleLogger>();
    inviwo::LogCentral::getPtr()->setVerbosity(inviwo::LogVerbosity::Error);
    inviwo::LogCentral::getPtr()->registerLogger(logger);

    ::testing::InitGoogleTest(&argc, argv);
    inviwo::ConfigurableGTestEventListener::setup();
    return RUN_ALL_TESTS();
}
