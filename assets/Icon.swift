import AppKit

// 在统一坐标系绘制每个分辨率，避免低分辨率图标反复缩放。
for points in [16,32,128,256,512] {
 for scale in 1...2 {
 let size = points * scale
 let rgb = CGColorSpaceCreateDeviceRGB()
 let c = CGContext(data:nil,width:size,height:size,bitsPerComponent:8,bytesPerRow:0,space:rgb,bitmapInfo:CGImageAlphaInfo.premultipliedLast.rawValue)!
 let factor = CGFloat(size)/1024
 c.scaleBy(x:factor,y:factor)
 let bounds = CGRect(x:100,y:100,width:824,height:824)
 let tile = CGPath(roundedRect:bounds,cornerWidth:188,cornerHeight:188,transform:nil)
 c.saveGState()
 c.setShadow(offset:CGSize(width:0,height:-14*factor),blur:24*factor,color:CGColor(gray:0,alpha:0.32))
 c.addPath(tile); c.fillPath()
 c.restoreGState()
 c.addPath(tile); c.clip()
 let colors = [CGColor(red:0.07,green:0.72,blue:0.96,alpha:1),CGColor(red:0.12,green:0.32,blue:0.93,alpha:1),CGColor(red:0.10,green:0.07,blue:0.48,alpha:1)]
 c.drawLinearGradient(CGGradient(colorsSpace:rgb,colors:colors as CFArray,locations:nil)!,start:CGPoint(x:190,y:940),end:CGPoint(x:800,y:80),options:[.drawsBeforeStartLocation,.drawsAfterEndLocation])
 c.setLineCap(.round); c.setLineJoin(.round); c.setLineWidth(78)
 func arrow(_ color:CGColor){
 c.setStrokeColor(color)
 c.move(to:CGPoint(x:370,y:738))
 c.addLine(to:CGPoint(x:370,y:318))
 c.move(to:CGPoint(x:241,y:441))
 c.addLine(to:CGPoint(x:370,y:310))
 c.addLine(to:CGPoint(x:499,y:441))
 c.strokePath()
 }
 arrow(CGColor(gray:1,alpha:1))
 c.translateBy(x:1024,y:1024); c.rotate(by:.pi)
 arrow(CGColor(red:0.33,green:1,blue:0.88,alpha:1))
 let png = NSBitmapImageRep(cgImage:c.makeImage()!).representation(using:.png,properties:[:])!
 let suffix = scale == 2 ? "@2x" : ""
 try png.write(to:URL(fileURLWithPath:"target/Fluxora.iconset/icon_\(points)x\(points)\(suffix).png"))
 }
}
