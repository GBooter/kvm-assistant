// P0 测试链探针（§2.7 / §7 第一步 3）：qmltestrunner + 对象树断言 + grabWindow 软件出图。
// 运行：QT_QUICK_BACKEND=software qmltestrunner -input tst_minimal.qml
import QtQuick 2.15
import QtQuick.Window 2.15
import QtTest 1.2
import org.deepin.dtk 1.0 as D

TestCase {
    id: testCase
    name: "MinimalDTKControls"
    when: windowShown
    width: 480
    height: 320

    D.Button {
        id: menuButton
        objectName: "menuButton"
        text: "File"
        x: 10; y: 10
    }

    D.Switch {
        id: themeSwitch
        objectName: "themeSwitch"
        text: "Dark"
        x: 10; y: 70
    }

    D.Button {
        id: langButton
        objectName: "langButton"
        text: "Language"
        x: 10; y: 130
    }

    D.Menu {
        id: fileMenu
        objectName: "fileMenu"
    }

    // 对象树断言：objectName 唯一、类型可加载（DTK 六类控件中的 4 类在此）
    function test_controls_exist() {
        compare(menuButton.objectName, "menuButton");
        compare(themeSwitch.objectName, "themeSwitch");
        compare(langButton.objectName, "langButton");
        verify(fileMenu !== null);
    }

    // 属性断言：Switch 可翻转（模拟 Tokens.dark 切换通路）
    function test_switch_toggle() {
        themeSwitch.checked = false;
        themeSwitch.checked = true;
        tryCompare(themeSwitch, "checked", true);
    }

    // grabWindow 软件后端出图断言：证明 §2.7 截图链可用。
    // 注：QML 侧 Window 无 grabWindow()（那是 C++ QQuickWindow API）；
    //     用 Item.grabToImage(callback) 异步出图，配合 tryVerify 等待回调。
    function test_grabWindow_software() {
        var win = testCase.Window.window;
        verify(win !== null);
        // QQuickView 在 QML 侧不是 Item；对其 contentItem（Item）grabToImage。
        var target = win.contentItem;
        verify(target !== null);
        // 与诊断版一致：回调里写 TestCase 自有属性 done，saveToFile 结果存 savedResult。
        grabDone = false;
        var ok = target.grabToImage(function(result) {
            if (result)
                testCase.savedResult = result.saveToFile("/tmp/p0_grab_software.png");
            testCase.grabDone = true;
        });
        verify(ok);
        tryVerify(function() { return testCase.grabDone; }, 5000);
        verify(testCase.savedResult === true);
    }
    property bool grabDone: false
    property bool savedResult: false
}
