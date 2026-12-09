import CryptoKit
import Foundation
import LocalAuthentication
import Security

/// The Secure Enclave signing key. Every signature needs Touch ID; the key dies when
/// fingerprints are added or removed.
public enum EnclaveKey {
    /// Whether this Mac can use Touch ID right now.
    public enum TouchIDState: Equatable {
        case ready
        /// The Mac has Touch ID, but no fingerprint is enrolled.
        case notEnrolled
        /// Too many failed tries: the Mac's password unlocks it again.
        case lockedOut
        /// No Touch ID on this Mac (or its keyboard is not connected), with the system's reason.
        case unavailable(String)

        /// What to tell the user, nil when ready.
        public var message: String? {
            switch self {
            case .ready:
                return nil
            case .notEnrolled:
                return tr("这台 Mac 还没有录入指纹。touchUnlock 要用 Touch ID 确认每一次解锁，先去录一个指纹。")
            case .lockedOut:
                return tr("Touch ID 因为多次识别失败被锁住了。锁一下屏再用密码登录这台 Mac，就恢复了。")
            case .unavailable:
                return tr("这台 Mac 没有可用的 Touch ID，touchUnlock 在这里用不了。需要带 Touch ID 的 MacBook，或者接上带 Touch ID 的妙控键盘。")
            }
        }

        /// The system's own reason, for when the message is not enough.
        public var detail: String? {
            if case .unavailable(let reason) = self { return reason }
            return nil
        }
    }

    public static func touchIDState() -> TouchIDState {
        var error: NSError?
        if LAContext().canEvaluatePolicy(.deviceOwnerAuthenticationWithBiometrics, error: &error) {
            return .ready
        }
        switch error.map({ LAError.Code(rawValue: $0.code) }) {
        case .some(.biometryNotEnrolled):
            return .notEnrolled
        case .some(.biometryLockout):
            return .lockedOut
        default:
            return .unavailable(error.map(describe) ?? tr("未知原因"))
        }
    }

    /// Creates a key and returns its `dataRepresentation`, a blob only this Mac's
    /// Secure Enclave can use.
    public static func generate() throws -> (blob: Data, publicKey: Data) {
        guard SecureEnclave.isAvailable else {
            throw TUError(tr("这台 Mac 没有 Secure Enclave（需要 Apple Silicon 或带 T2 芯片的 Mac）"))
        }
        if let message = touchIDState().message {
            throw TUError(message)
        }
        var cfError: Unmanaged<CFError>?
        guard let access = SecAccessControlCreateWithFlags(
            nil, kSecAttrAccessibleWhenUnlockedThisDeviceOnly,
            [.privateKeyUsage, .biometryCurrentSet], &cfError) else {
            let detail = cfError?.takeRetainedValue().localizedDescription ?? tr("未知错误")
            throw TUError(tr("创建密钥访问控制失败：\(detail)"))
        }
        do {
            let key = try SecureEnclave.P256.Signing.PrivateKey(accessControl: access)
            return (key.dataRepresentation, key.publicKey.x963Representation)
        } catch {
            throw TUError(tr("生成密钥失败：\(describe(error))"))
        }
    }

    /// X9.63 public key (65 bytes). Does not prompt.
    public static func publicKey(blob: Data) throws -> Data {
        try load(blob: blob, context: nil).publicKey.x963Representation
    }

    /// Signs with Touch ID and returns raw r‖s (64 bytes). `reason` is shown in the prompt.
    /// `cancellation` takes the Touch ID dialog away when it is cancelled.
    public static func sign(_ message: Data, blob: Data, reason: String,
                            cancellation: SignCancellation? = nil) throws -> Data {
        let context = LAContext()
        context.localizedReason = reason
        cancellation?.onCancel { context.invalidate() }
        let key = try load(blob: blob, context: context)
        do {
            return try key.signature(for: message).rawRepresentation
        } catch {
            if isCancellation(error) {
                throw TUError.cancelled
            }
            throw TUError(tr("Touch ID 签名失败：\(describe(error))。指纹增删后密钥会作废：重新生成密钥，再重新配对"))
        }
    }

    private static func load(blob: Data, context: LAContext?) throws -> SecureEnclave.P256.Signing.PrivateKey {
        do {
            return try SecureEnclave.P256.Signing.PrivateKey(dataRepresentation: blob,
                                                             authenticationContext: context)
        } catch {
            throw TUError(tr("载入密钥失败：\(describe(error))。密钥只能在生成它的 Mac 上使用：重新生成密钥，再重新配对"))
        }
    }

    private static func isCancellation(_ error: Error) -> Bool {
        let cancelCodes = [LAError.userCancel.rawValue, LAError.appCancel.rawValue,
                           LAError.systemCancel.rawValue, LAError.invalidContext.rawValue]
        var current: NSError? = error as NSError
        while let ns = current {
            if ns.domain == LAError.errorDomain, cancelCodes.contains(ns.code) {
                return true
            }
            current = ns.userInfo[NSUnderlyingErrorKey] as? NSError
        }
        return false
    }

    private static func describe(_ error: Error) -> String {
        let ns = error as NSError
        return "\(ns.localizedDescription) (\(ns.domain) \(ns.code))"
    }
}
