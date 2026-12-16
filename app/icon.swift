// logo -> AppIcon.iconset: the logo on a white macOS tile.   swift icon.swift logo.webp out.iconset
import AppKit
let a=CommandLine.arguments, src=CGImageSourceCreateWithURL(URL(fileURLWithPath:a[1]) as CFURL,nil)!, img=CGImageSourceCreateImageAtIndex(src,0,nil)!
let cs=CGColorSpace(name:CGColorSpace.sRGB)!
func ctx(_ w:Int,_ h:Int)->CGContext{ let c=CGContext(data:nil,width:w,height:h,bitsPerComponent:8,bytesPerRow:w*4,space:cs,bitmapInfo:CGImageAlphaInfo.premultipliedLast.rawValue)!; c.interpolationQuality = .high; return c }
// find the artwork
let W=img.width,H=img.height, c0=ctx(W,H); c0.setFillColor(.white); c0.fill(CGRect(x:0,y:0,width:W,height:H)); c0.draw(img,in:CGRect(x:0,y:0,width:W,height:H))
let p=c0.data!.bindMemory(to:UInt8.self,capacity:W*H*4); var x0=W,x1=0,y0=H,y1=0
for y in 0..<H{ for x in 0..<W{ let i=(y*W+x)*4; if min(p[i],p[i+1],p[i+2])<200 { x0=min(x0,x);x1=max(x1,x);y0=min(y0,y);y1=max(y1,y) } } }
let art=c0.makeImage()!.cropping(to:CGRect(x:x0,y:y0,width:x1-x0+1,height:y1-y0+1))!
print("artwork",x0,y0,x1,y1)
for (n,s) in [("16x16",16),("16x16@2x",32),("32x32",32),("32x32@2x",64),("128x128",128),("128x128@2x",256),("256x256",256),("256x256@2x",512),("512x512",512),("512x512@2x",1024)] {
    let c=ctx(s,s), k=CGFloat(s)/1024; c.scaleBy(x:k,y:k)
    let tile=CGRect(x:100,y:100,width:824,height:824), path=CGPath(roundedRect:tile,cornerWidth:185,cornerHeight:185,transform:nil)
    c.saveGState(); c.setShadow(offset:CGSize(width:0,height:-10*k),blur:20*k,color:CGColor(gray:0,alpha:0.3)); c.addPath(path); c.setFillColor(.white); c.fillPath(); c.restoreGState()
    c.addPath(path); c.clip()
    let h:CGFloat=680, w=h*CGFloat(art.width)/CGFloat(art.height)
    c.setBlendMode(.multiply); c.draw(art,in:CGRect(x:512-w/2,y:512-h/2,width:w,height:h))
    let d=NSBitmapImageRep(cgImage:c.makeImage()!).representation(using:.png,properties:[:])!; try! d.write(to:URL(fileURLWithPath:a[2]+"/icon_\(n).png"))
}
