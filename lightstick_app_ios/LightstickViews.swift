import UIKit

final class LightstickPreviewView: UIView {
    private var lightColor: UIColor = UIColor(red: 0, green: 1, blue: 1, alpha: 1)
    private var isPowerOn: Bool = true

    override init(frame: CGRect) {
        super.init(frame: frame)
        backgroundColor = .clear
        isOpaque = false
    }

    required init?(coder: NSCoder) {
        super.init(coder: coder)
        backgroundColor = .clear
        isOpaque = false
    }

    func setPreview(color: UIColor, power: Bool) {
        lightColor = color
        isPowerOn = power
        setNeedsDisplay()
    }

    override func draw(_ rect: CGRect) {
        guard let ctx = UIGraphicsGetCurrentContext() else { return }
        let w = rect.width
        let h = rect.height
        let cx = w / 2.0

        // Outer glow when power is ON
        if isPowerOn {
            let glowColor = lightColor.withAlphaComponent(0.28).cgColor
            let clearColor = lightColor.withAlphaComponent(0.0).cgColor
            if let gradient = CGGradient(
                colorsSpace: CGColorSpaceCreateDeviceRGB(),
                colors: [glowColor, clearColor] as CFArray,
                locations: [0.0, 1.0]
            ) {
                let center = CGPoint(x: cx, y: h * 0.36)
                ctx.drawRadialGradient(
                    gradient,
                    startCenter: center,
                    startRadius: 6,
                    endCenter: center,
                    endRadius: min(w, h) * 0.45,
                    options: []
                )
            }
        }

        // Lightstick dome / tube
        let tubeW = min(w * 0.42, 42)
        let tubeH = h * 0.56
        let tubeRect = CGRect(x: cx - tubeW / 2, y: h * 0.08, width: tubeW, height: tubeH)
        let tubePath = UIBezierPath(roundedRect: tubeRect, cornerRadius: tubeW / 2)
        let fill = isPowerOn ? lightColor : UIColor(white: 0.78, alpha: 1.0)
        fill.setFill()
        tubePath.fill()

        UIColor(white: 1.0, alpha: 0.45).setStroke()
        tubePath.lineWidth = 1.5
        tubePath.stroke()

        // Handle
        let handleW = tubeW * 0.68
        let handleY = tubeRect.maxY - 2
        let handleH = h * 0.28
        let handleRect = CGRect(x: cx - handleW / 2, y: handleY, width: handleW, height: handleH)
        let handlePath = UIBezierPath(roundedRect: handleRect, cornerRadius: 8)
        UIColor(red: 0.16, green: 0.18, blue: 0.24, alpha: 1.0).setFill()
        handlePath.fill()
    }
}

final class HuePickerView: UIView {
    var onChange: ((Int) -> Void)?
    var onCommit: ((Int) -> Void)?

    private var hue: Int = 180
    private let trackHeight: CGFloat = 14
    private let thumbRadius: CGFloat = 12

    override init(frame: CGRect) {
        super.init(frame: frame)
        backgroundColor = .clear
        isOpaque = false
    }

    required init?(coder: NSCoder) {
        super.init(coder: coder)
        backgroundColor = .clear
        isOpaque = false
    }

    func setHue(_ newHue: Int) {
        hue = max(0, min(359, newHue))
        setNeedsDisplay()
    }

    func getHue() -> Int {
        return hue
    }

    override func draw(_ rect: CGRect) {
        guard let ctx = UIGraphicsGetCurrentContext() else { return }
        let pad = thumbRadius + 2
        let trackW = max(1, rect.width - pad * 2)
        let trackY = (rect.height - trackHeight) / 2
        let trackRect = CGRect(x: pad, y: trackY, width: trackW, height: trackHeight)

        let path = UIBezierPath(roundedRect: trackRect, cornerRadius: trackHeight / 2)
        ctx.saveGState()
        path.addClip()

        let colors: [CGColor] = [
            UIColor(hue: 0.0 / 6.0, saturation: 1, brightness: 1, alpha: 1).cgColor,
            UIColor(hue: 1.0 / 6.0, saturation: 1, brightness: 1, alpha: 1).cgColor,
            UIColor(hue: 2.0 / 6.0, saturation: 1, brightness: 1, alpha: 1).cgColor,
            UIColor(hue: 3.0 / 6.0, saturation: 1, brightness: 1, alpha: 1).cgColor,
            UIColor(hue: 4.0 / 6.0, saturation: 1, brightness: 1, alpha: 1).cgColor,
            UIColor(hue: 5.0 / 6.0, saturation: 1, brightness: 1, alpha: 1).cgColor,
            UIColor(hue: 1.0, saturation: 1, brightness: 1, alpha: 1).cgColor
        ]
        if let gradient = CGGradient(
            colorsSpace: CGColorSpaceCreateDeviceRGB(),
            colors: colors as CFArray,
            locations: [0.0, 1.0 / 6.0, 2.0 / 6.0, 3.0 / 6.0, 4.0 / 6.0, 5.0 / 6.0, 1.0]
        ) {
            ctx.drawLinearGradient(
                gradient,
                start: CGPoint(x: trackRect.minX, y: trackRect.midY),
                end: CGPoint(x: trackRect.maxX, y: trackRect.midY),
                options: []
            )
        }
        ctx.restoreGState()

        // Thumb
        let ratio = CGFloat(hue) / 359.0
        let cx = trackRect.minX + ratio * trackRect.width
        let cy = rect.height / 2
        let thumbRect = CGRect(x: cx - thumbRadius, y: cy - thumbRadius, width: thumbRadius * 2, height: thumbRadius * 2)

        UIColor(hue: CGFloat(hue) / 360.0, saturation: 1, brightness: 1, alpha: 1).setFill()
        UIBezierPath(ovalIn: thumbRect).fill()

        UIColor.white.setStroke()
        let border = UIBezierPath(ovalIn: thumbRect)
        border.lineWidth = 3
        border.stroke()
    }

    private func updateHue(from touches: Set<UITouch>, commit: Bool) {
        guard let touch = touches.first else { return }
        let x = touch.location(in: self).x
        let pad = thumbRadius + 2
        let trackW = max(1, bounds.width - pad * 2)
        let ratio = max(0, min(1, (x - pad) / trackW))
        let newHue = Int(round(ratio * 359.0))
        if newHue != hue {
            hue = newHue
            setNeedsDisplay()
            onChange?(hue)
        }
        if commit {
            onCommit?(hue)
        }
    }

    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
        updateHue(from: touches, commit: false)
    }

    override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
        updateHue(from: touches, commit: false)
    }

    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {
        updateHue(from: touches, commit: true)
    }

    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) {
        onCommit?(hue)
    }
}

enum LightstickStyle {
    static let bgPage = UIColor(red: 0.96, green: 0.97, blue: 0.99, alpha: 1)
    static let ink = UIColor(red: 0.11, green: 0.13, blue: 0.19, alpha: 1)
    static let muted = UIColor(red: 0.43, green: 0.47, blue: 0.56, alpha: 1)
    static let primary = UIColor(red: 0.38, green: 0.27, blue: 0.93, alpha: 1)
    static let primarySoft = UIColor(red: 0.92, green: 0.90, blue: 0.99, alpha: 1)
    static let quickColors: [UIColor] = [
        UIColor(red: 1.0, green: 0.0, blue: 0.0, alpha: 1),
        UIColor(red: 1.0, green: 0.58, blue: 0.0, alpha: 1),
        UIColor(red: 1.0, green: 1.0, blue: 0.0, alpha: 1),
        UIColor(red: 0.0, green: 1.0, blue: 0.0, alpha: 1),
        UIColor(red: 0.0, green: 0.48, blue: 1.0, alpha: 1),
        UIColor(red: 0.67, green: 0.0, blue: 1.0, alpha: 1)
    ]

    static func makeCard() -> UIView {
        let v = UIView()
        v.backgroundColor = .white
        v.layer.cornerRadius = 16
        v.layer.shadowColor = UIColor.black.cgColor
        v.layer.shadowOpacity = 0.06
        v.layer.shadowOffset = CGSize(width: 0, height: 2)
        v.layer.shadowRadius = 8
        return v
    }

    static func hexString(from color: UIColor) -> String {
        var r: CGFloat = 0, g: CGFloat = 0, b: CGFloat = 0, a: CGFloat = 0
        color.getRed(&r, green: &g, blue: &b, alpha: &a)
        return String(format: "#%02X%02X%02X", Int(round(r * 255)), Int(round(g * 255)), Int(round(b * 255)))
    }

    static func color(fromHex hex: String) -> UIColor? {
        var c = hex.trimmingCharacters(in: .whitespacesAndNewlines).uppercased()
        if c.hasPrefix("#") { c.removeFirst() }
        guard c.count == 6, let rgb = UInt32(c, radix: 16) else { return nil }
        return UIColor(
            red: CGFloat((rgb >> 16) & 0xFF) / 255.0,
            green: CGFloat((rgb >> 8) & 0xFF) / 255.0,
            blue: CGFloat(rgb & 0xFF) / 255.0,
            alpha: 1.0
        )
    }
}
