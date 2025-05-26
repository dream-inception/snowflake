document.addEventListener('DOMContentLoaded', () => {
    fetch('/device-status')  // 发送请求获取设备状态
    .then(response => {
        if (!response.ok) {
            throw new Error('Failed to fetch device status');
        }
        return response.json();
    })
    .then(data => {
        // 更新 Wi-Fi、BLE 和 HomeKit 的状态图标（之前的逻辑）
        const wifiIcon = document.getElementById('wifi-icon');
        const bleIcon = document.getElementById('ble-icon');
        const homekitIcon = document.getElementById('homekit-icon');
        
        wifiIcon.className = data.wifi ? 'fas fa-wifi connected' : 'fas fa-wifi disconnected';
        bleIcon.className = data.ble ? 'fas fa-bluetooth enabled' : 'fas fa-bluetooth disabled';
        homekitIcon.className = data.homekit ? 'fas fa-home configured' : 'fas fa-home not-configured';

        // 将获取到的 ssid 和密码填入输入框
        const ssidInput = document.getElementById('ssid');
        const passwordInput = document.getElementById('password');

        if (data.ssid) {
            ssidInput.value = data.ssid;  // 填入获取到的 SSID
        }
        
        if (data.password) {
            passwordInput.value = data.password;  // 填入获取到的密码
        }

        const wifi_csi = document.getElementById('wifi-csi');
        wifi_csi.checked = data.wifi_csi;
    })
    .catch(error => {
        console.error('Error fetching device status:', error);
        showError('获取设备状态失败');  // 显示错误提示
    });

    // 标签页切换
    const navButtons = document.querySelectorAll('.nav-btn');
    const tabs = document.querySelectorAll('.tab');

    navButtons.forEach(button => {
        button.addEventListener('click', () => {
            // 移除所有激活状态
            navButtons.forEach(btn => btn.classList.remove('active'));
            tabs.forEach(tab => tab.style.display = 'none');

            // 激活当前按钮和显示对应标签页
            button.classList.add('active');
            const targetTab = document.getElementById(button.getAttribute('data-tab'));
            targetTab.style.display = 'block';

            // 发送页面切换的 POST 请求
            sendPostRequest('/page-switch', { page: button.getAttribute('data-tab') });
        });
    });

    // 初始化显示第一个标签页
    tabs.forEach(tab => tab.style.display = 'none');
    document.getElementById('network-config').style.display = 'block';

    // 网络配置表单提交
    const networkForm = document.getElementById('network-form');
    networkForm.addEventListener('submit', (e) => {
        e.preventDefault();
        const ssid = document.getElementById('ssid').value.trim();
        const password = document.getElementById('password').value.trim();

        if (password.length < 8) {
            alert('密码长度必须至少为8个字符。');
            return;
        }

        sendPostRequest('/network-config', { ssid, password });
    });

    // 显示/隐藏密码功能
    const togglePasswordBtn = document.getElementById('toggle-password');
    const passwordInput = document.getElementById('password');
    togglePasswordBtn.addEventListener('click', () => {
        const type = passwordInput.getAttribute('type') === 'password' ? 'text' : 'password';
        passwordInput.setAttribute('type', type);
        togglePasswordBtn.innerHTML = type === 'password' ? '<i class="fas fa-eye"></i>' : '<i class="fas fa-eye-slash"></i>';
    });


    const lamp = document.getElementById('lamp');
    const brightnessSlider = document.getElementById('brightness');
    const colorTempSlider = document.getElementById('colorTemp');
    const brightnessDisplay = document.getElementById('brightnessDisplay');
    const colorTempDisplay = document.getElementById('colorTempDisplay');
    const presetButtons = document.querySelectorAll('.preset-buttons button');

    let lampOn = true;

    // 色温转换为 RGB 的函数
    // 参考：http://www.tannerhelland.com/4435/convert-temperature-rgb-algorithm-code/
    function colorTemperatureToRGB(kelvin) {
        let temperature = kelvin / 100;
        let red, green, blue;

        // 计算红色
        if (temperature <= 66) {
            red = 255;
        } else {
            red = temperature - 60;
            red = 329.698727446 * Math.pow(red, -0.1332047592);
            red = Math.max(0, Math.min(255, red));
        }

        // 计算绿色
        if (temperature <= 66) {
            green = 99.4708025861 * Math.log(temperature) - 161.1195681661;
            green = Math.max(0, Math.min(255, green));
        } else {
            green = temperature - 60;
            green = 288.1221695283 * Math.pow(green, -0.0755148492);
            green = Math.max(0, Math.min(255, green));
        }

        // 计算蓝色
        if (temperature >= 66) {
            blue = 255;
        } else if (temperature <= 19) {
            blue = 0;
        } else {
            blue = temperature - 10;
            blue = 138.5177312231 * Math.log(blue) - 305.0447927307;
            blue = Math.max(0, Math.min(255, blue));
        }

        return `rgb(${Math.round(red)}, ${Math.round(green)}, ${Math.round(blue)})`;
    }

    function updateLamp() {
        const brightness = lampOn ? brightnessSlider.value : 0;
        const colorTemp = colorTempSlider.value;

        // 更新显示值
        brightnessDisplay.textContent = `${brightness}%`;
        colorTempDisplay.textContent = `${colorTemp}K`;

        // 更新 CSS 变量
        document.documentElement.style.setProperty('--brightness', brightness + '%');
        document.documentElement.style.setProperty('--color-temp', colorTemp + 'K');

        // 计算色温对应的颜色
        const rgbColor = colorTemperatureToRGB(colorTemp);
        document.documentElement.style.setProperty('--lamp-color', rgbColor);

        // 更新图标颜色
        lamp.style.color = rgbColor;

        // 更新灯泡的透明度
        document.documentElement.style.setProperty('--lamp-opacity', lampOn ? 1 : 0.3);

        // 保存到 localStorage
        localStorage.setItem('brightness', brightnessSlider.value);
        localStorage.setItem('colorTemp', colorTemp);
        localStorage.setItem('lampOn', lampOn);
    }

    // 节流函数, 保证在一段时间内只执行一次
    function throttleWithTrailing(fn, delay) {
        let lastCallTime = 0;
        let timeoutId = null;
        
        return function (...args) {
            const now = Date.now();
            const remaining = delay - (now - lastCallTime);
        
            if (remaining <= 0) {
            // 如果超过了延迟时间，立即执行函数
            if (timeoutId) {
                clearTimeout(timeoutId);
                timeoutId = null;
            }
            lastCallTime = now;
            fn.apply(this, args);
            } else {
            // 否则，计划在剩余时间后执行最后一次调用
            if (timeoutId) clearTimeout(timeoutId);
                timeoutId = setTimeout(() => {
                    lastCallTime = Date.now();
                    fn.apply(this, args);
                    timeoutId = null;
                }, remaining);
            }
        };
    }

    const sendPostRequest_white = throttleWithTrailing(() => {
        sendPostRequest('/white-settings', { brightness: Number(brightnessSlider.value), colorTemp: Number(colorTempSlider.value), on: Number(lampOn) });
    }, 100);

    // 初始化
    window.addEventListener('DOMContentLoaded', () => {
        const savedBrightness = localStorage.getItem('brightness');
        const savedColorTemp = localStorage.getItem('colorTemp');
        const savedLampOn = localStorage.getItem('lampOn');

        if (savedBrightness) {
            brightnessSlider.value = savedBrightness;
        }
        if (savedColorTemp) {
            colorTempSlider.value = savedColorTemp;
        }
        if (savedLampOn) {
            lampOn = savedLampOn === 'true';
        }

        updateLamp();
    });

    // 监听滑条变化
    brightnessSlider.addEventListener('input', () => {
        lampOn = true; // 调节亮度时自动打开灯泡
        updateLamp();
        sendPostRequest_white();
    });
    colorTempSlider.addEventListener('input', () => {
        lampOn = true; // 调节色温时自动打开灯泡
        updateLamp();
        sendPostRequest_white();
    });

    // 预设模式按钮事件监听
    presetButtons.forEach(button => {
        button.addEventListener('click', () => {
            const presetBrightness = button.getAttribute('data-brightness');
            const presetColorTemp = button.getAttribute('data-color-temp');

            brightnessSlider.value = presetBrightness;
            colorTempSlider.value = presetColorTemp;
            lampOn = true;
            updateLamp();
            sendPostRequest_white();
        });
    });

    // 点击灯泡图标，切换开关
    brightness_temp = brightnessSlider.value;

    lamp.addEventListener('click', () => {
        lampOn = !lampOn;
        if (!lampOn) {
            brightness_temp = brightnessSlider.value;
            brightnessSlider.value = 0;
        } else {
            brightnessSlider.value = brightness_temp;
        }
        updateLamp();
        sendPostRequest_white();
    });

    // 彩灯设置
    // 初始化 Iro Color Picker
    var colorPicker = new iro.ColorPicker("#colorPicker", {
        // color picker options
        // Option guide: https://iro.js.org/guide.html#color-picker-options
        width: 280,
        color: "rgb(255, 0, 0)",
        borderWidth: 1,
        borderColor: "#fff",
      });
      
      // handle click events on the swatch
      
      var swatchGrid = document.getElementById('swatch-grid');
      
      swatchGrid.addEventListener('click', function(e) {
        var clickTarget = e.target;
        // read data-color attribute
        if (clickTarget.dataset.color) {
          // update the color picker
          colorPicker.color.set(clickTarget.dataset.color);
        }
      });
      
      // update the "selected color" values whenever the color changes
      // https://iro.js.org/guide.html#color-picker-events
      
      var values = document.getElementById("values");
      colorPicker.on(["color:init", "color:change"], function(color){
        // Show the current color in different formats
        // Using the selected color: https://iro.js.org/guide.html#selected-color-api
        values.innerHTML = [
          "hex: " + color.hexString,
          "rgb: " + color.rgbString,
          "hsl: " + color.hslString,
        ].join("<br>");
      });

    sendPostRequest_color = throttleWithTrailing(() => {
        sendPostRequest('/color-settings', { hue: Math.floor(colorPicker.color.hsv.h), saturation: Math.floor(colorPicker.color.hsv.s), value: Math.floor(colorPicker.color.hsv.v) });
    }, 50);

    colorPicker.on('color:change', (color) => {
        const hex = color.hexString;
        const hsv = color.hsv;
        // sendPostRequest('/color-settings', { hue: Math.floor(hsv.h), saturation: Math.floor(hsv.s), value: Math.floor(hsv.v) });
        sendPostRequest_color();
    });

    // 场景选择
    const sceneButtons = document.querySelectorAll('.scene-btn');
    sceneButtons.forEach(btn => {
        btn.addEventListener('click', () => {
            const scene = btn.getAttribute('data-scene');
            sendPostRequest('/scene-selection', { scene });
        });
    });

    const switchElement = document.getElementById("wifi-csi");
    // switchElement.addEventListener('change', () => {
    //     const wifi_csi = switchElement.checked ? 1 : 0;
    //     sendPostRequest('/wifi-csi', { wifi_csi });
    // });

    // 定时开关表单提交
    const timerForm = document.getElementById('timer-form');
    timerForm.addEventListener('submit', (e) => {
        e.preventDefault();
        const sleep = document.getElementById('timer-on').value;
        const wake = document.getElementById('timer-off').value;
        const csi  =  document.getElementById('wifi-csi').checked ? 1 : 0;

        if (sleep.valueOf() > wake.valueOf()) {
            showError('睡眠时间不能晚于唤醒时间');
            return;
        }

        sendPostRequest('/nightlight-config', { sleep, wake, csi });
    });

    function showError(message) {
        const errorMessage = document.getElementById('error-message');
        errorMessage.textContent = message;
        errorMessage.style.display = 'block';
    
        // 3秒后自动隐藏
        setTimeout(() => {
            errorMessage.style.display = 'none';
        }, 3000);
    }    

    // 通用发送 POST 请求函数
    function sendPostRequest(endpoint, data) {
        fetch(endpoint, {
            method: 'POST',
            headers: {
                'Content-Type': 'application/json'
            },
            body: JSON.stringify(data)
        })
        .then(response => {
            if (!response.ok) {
                throw new Error(`HTTP error! status: ${response.status}`);
            }
            return response.json();
        })
        .then(data => {
            console.log('Success:', data);
            // 请求成功时无提示
        })
        .catch(error => {
            console.error('Error:', error);
            showError('控制失败，请检查网络');
        });
    }
});

