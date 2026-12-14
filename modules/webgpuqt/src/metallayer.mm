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

#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>
#import <QuartzCore/CATransaction.h>

namespace inviwo::webgpu {

// Qt owns the NSView and can wrap its Metal surface in a QContainerLayer.
// Keep that hierarchy intact and let the view retain the presentation layer.
void* metalLayer(void* nativeView, double scale, int width, int height) {
    auto* view = (__bridge NSView*)nativeView;
    if (!view) return nullptr;
    if (!view.layer) view.wantsLayer = YES;
    CALayer* root = view.layer;
    if (!root) return nullptr;
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    CAMetalLayer* layer = nil;
    if ([root isKindOfClass:[CAMetalLayer class]]) {
        layer = (CAMetalLayer*)root;
    } else {
        for (CALayer* child in root.sublayers) {
            if ([child isKindOfClass:[CAMetalLayer class]]) {
                layer = (CAMetalLayer*)child;
                break;
            }
        }
        if (!layer) {
            layer = [CAMetalLayer layer];
            [root addSublayer:layer];
        }
        layer.frame = root.bounds;
    }
    layer.contentsScale = scale;
    layer.drawableSize = CGSizeMake(width, height);
    [CATransaction commit];
    return (__bridge void*)layer;
}

}  // namespace inviwo::webgpu
