import CryptoKit
import Foundation
import LocalAuthentication
import Security

/// The Secure Enclave signing key. Every signature needs Touch ID; the key dies when
/// fingerprints are added or removed.
public enum EnclaveKey {
    /// Creates a key and returns its `dataRepresentation`, a blob only this Mac's
    /// Secure Enclave can use.
    public static func generate() throws -> (blob: Data, publicKey: Data) {
        guard SecureEnclave.isAvailable else {
            throw TUError("这台 Mac 没有 Secure Enclave（需要 Apple Silicon 或带 T2 芯片的 Mac）")
        }
        var laError: NSError?
        guard LAContext().canEvaluatePolicy(.deviceOwnerAuthenticationWithBiometrics, error: &laError) else {
            let detail = laError.map(describe) ?? "未知原因"
            throw TUError("这台 Mac 现在用不了 Touch ID：\(detail)。需要带 Touch ID 的 Mac，并且在「系统设置 → Touch ID 与密码」里录入了指纹")
        }
        var cfError: Unmanaged<CFError>?
        guard let access = SecAccessControlCreateWithFlags(
            nil, kSecAttrAccessibleWhenUnlockedThisDeviceOnly,
            [.privateKeyUsage, .biometryCurrentSet], &cfError) else {
            let detail = cfError?.takeRetainedValue().localizedDescription ?? "未知错误"
            throw TUError("创建密钥访问控制失败：\(detail)")
        }
        do {
            let key = try SecureEnclave.P256.Signing.PrivateKey(accessControl: access)
            return (key.dataRepresentation, key.publicKey.x963Representation)
        } catch {
            throw TUError("生成密钥失败：\(describe(error))")
        }
    }

    /// X9.63 public key (65 bytes). Does not prompt.
    public static func publicKey(blob: Data) throws -> Data {
        try load(blob: blob, context: nil).publicKey.x963Representation
    }

    /// Signs with Touch ID and returns raw r‖s (64 bytes). `reason` is shown in the prompt.
    public static func sign(_ message: Data, blob: Data, reason: String) throws -> Data {
        let context = LAContext()
        context.localizedReason = reason
        let key = try load(blob: blob, context: context)
        do {
            return try key.signature(for: message).rawRepresentation
        } catch {
            if isCancellation(error) {
                throw TUError.cancelled
            }
            throw TUError("Touch ID 签名失败：\(describe(error))。指纹增删后密钥会作废，需重新 keygen 并在 Windows 上 pair")
        }
    }

    private static func load(blob: Data, context: LAContext?) throws -> SecureEnclave.P256.Signing.PrivateKey {
        do {
            return try SecureEnclave.P256.Signing.PrivateKey(dataRepresentation: blob,
                                                             authenticationContext: context)
        } catch {
            throw TUError("载入密钥失败：\(describe(error))。密钥只能在生成它的 Mac 上使用；重新运行 touchunlock keygen --force")
        }
    }

    private static func isCancellation(_ error: Error) -> Bool {
        let cancelCodes = [LAError.userCancel.rawValue, LAError.appCancel.rawValue,
                           LAError.systemCancel.rawValue]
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
