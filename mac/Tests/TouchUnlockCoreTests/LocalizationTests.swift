import XCTest

@testable import TouchUnlockCore

final class LocalizationTests: XCTestCase {
    func testEachLanguage() {
        XCTAssertEqual(tr("已解锁", in: .zh), "已解锁")
        XCTAssertEqual(tr("已解锁", in: .en), "Unlocked")
        XCTAssertEqual(tr("已解锁", in: .ja), "ロックを解除しました")
    }

    func testValuesGoInInOrder() {
        let name = "PC-1", code = "123 456"
        XCTAssertEqual(tr("请在 \(name) 上点「确定」。配对码 \(code)", in: .zh), "请在 PC-1 上点「确定」。配对码 123 456")
        XCTAssertEqual(tr("请在 \(name) 上点「确定」。配对码 \(code)", in: .en), "Click OK on PC-1. Pairing code 123 456")
        // a value that looks like a placeholder is not filled in again
        let odd = "%@"
        XCTAssertEqual(tr("收到 \(odd)", in: .en), "received %@")
    }

    func testEveryTranslationKeepsItsPlaceholders() {
        for (key, value) in translations {
            let count = key.components(separatedBy: "%@").count
            XCTAssertEqual(value.en.components(separatedBy: "%@").count, count, key)
            XCTAssertEqual(value.ja.components(separatedBy: "%@").count, count, key)
            XCTAssertFalse(value.en.isEmpty || value.ja.isEmpty, key)
        }
    }

    func testATextWithoutTranslationShowsItsOriginal() {
        XCTAssertEqual(tr("没有翻译的话", in: .en), "没有翻译的话")
    }
}
