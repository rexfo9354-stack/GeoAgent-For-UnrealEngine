window.DEVICE_TREE = [
    {
        "label": "#1泵站区域",
        "deviceId": "EQ‑001",
        "deviceType": "水工设备",
        "threeMeshName": "main_transformer_area_01",
        "cameraChannel": "",
        "stationArea": "大坝坝区",
        "children": [
            {
                "label": "1号水轮机组",
                "deviceId": "EQ‑001‑01",
                "deviceType": "水工设备",
                "threeMeshName": "transformer_01",
                "cameraChannel": "",
                "stationArea": "大坝坝区",
                "children": []
            },
            {
                "label": "1号泄洪闸",
                "deviceId": "EQ‑001‑02",
                "deviceType": "水工设备",
                "threeMeshName": "disconnect_switch_high_01",
                "cameraChannel": "",
                "stationArea": "大坝坝区",
                "children": []
            },
            {
                "label": "2号泄洪闸",
                "deviceId": "EQ‑001‑03",
                "deviceType": "水工设备",
                "threeMeshName": "breaker_low_01",
                "cameraChannel": "",
                "stationArea": "大坝坝区",
                "children": []
            },
            {
                "label": "检修闸门",
                "deviceId": "EQ‑001‑04",
                "deviceType": "水工设备",
                "threeMeshName": "ground_switch_neutral_01",
                "cameraChannel": "",
                "stationArea": "大坝坝区",
                "children": []
            }
        ]
    },
    {
        "label": "进水口系统",
        "deviceId": "EQ‑002",
        "deviceType": "水工设备",
        "threeMeshName": "high_voltage_incoming_cabinet_area",
        "cameraChannel": "",
        "stationArea": "进水口区域",
        "children": [
            {
                "label": "进口事故闸门",
                "deviceId": "EQ‑002‑01",
                "deviceType": "水工设备",
                "threeMeshName": "incoming_breaker",
                "cameraChannel": "",
                "stationArea": "进水口区域",
                "children": []
            },
            {
                "label": "拦污栅",
                "deviceId": "EQ‑002‑02",
                "deviceType": "水工设备",
                "threeMeshName": "up_incoming_disconnect",
                "cameraChannel": "",
                "stationArea": "进水口区域",
                "children": []
            },
            {
                "label": "清污机",
                "deviceId": "EQ‑002‑03",
                "deviceType": "水工设备",
                "threeMeshName": "down_incoming_disconnect",
                "cameraChannel": "",
                "stationArea": "进水口区域",
                "children": []
            },
            {
                "label": "进口水位计、流量计",
                "deviceId": "EQ‑002‑04",
                "deviceType": "水工设备",
                "threeMeshName": "incoming_ct_pt",
                "cameraChannel": "",
                "stationArea": "进水口区域",
                "children": []
            }
        ]
    },
    {
        "label": "输水系统",
        "deviceId": "EQ‑003",
        "deviceType": "水工设备",
        "threeMeshName": "busbar_area",
        "cameraChannel": "",
        "stationArea": "输水洞区域",
        "children": [
            {
                "label": "1号输水洞",
                "deviceId": "EQ‑003‑01",
                "deviceType": "水工设备",
                "threeMeshName": "busbar_section_one",
                "cameraChannel": "",
                "stationArea": "输水洞区域",
                "children": []
            },
            {
                "label": "2号输水洞",
                "deviceId": "EQ‑003‑02",
                "deviceType": "水工设备",
                "threeMeshName": "busbar_section_two",
                "cameraChannel": "",
                "stationArea": "输水洞区域",
                "children": []
            },
            {
                "label": "连通阀、检修阀",
                "deviceId": "EQ‑003‑03",
                "deviceType": "水工设备",
                "threeMeshName": "bus_tie_equipment",
                "cameraChannel": "",
                "stationArea": "输水洞区域",
                "children": []
            }
        ]
    },
    {
        "label": "尾水系统",
        "deviceId": "EQ‑004",
        "deviceType": "水工设备",
        "threeMeshName": "feed_out_cabinet_area",
        "cameraChannel": "",
        "stationArea": "主厂房",
        "children": [
            {
                "label": "1号尾水闸",
                "deviceId": "EQ‑004‑01",
                "deviceType": "水工设备",
                "threeMeshName": "kv10_out_cabinet_01",
                "cameraChannel": "",
                "stationArea": "主厂房",
                "children": []
            },
            {
                "label": "2号尾水闸",
                "deviceId": "EQ‑004‑02",
                "deviceType": "水工设备",
                "threeMeshName": "kv10_out_cabinet_02",
                "cameraChannel": "",
                "stationArea": "主厂房",
                "children": []
            },
            {
                "label": "生态泄放阀",
                "deviceId": "EQ‑004‑03",
                "deviceType": "水工设备",
                "threeMeshName": "capacitor_compensate_cabinet",
                "cameraChannel": "",
                "stationArea": "渗漏集水井",
                "children": []
            }
        ]
    },
    {
        "label": "安全监测",
        "deviceId": "EQ‑005",
        "deviceType": "水工设备",
        "threeMeshName": "lightning_ground_group",
        "cameraChannel": "",
        "stationArea": "枢纽户外全域",
        "children": [
            {
                "label": "大坝避雷设施",
                "deviceId": "EQ‑005‑01",
                "deviceType": "水工设备",
                "threeMeshName": "lightning_rod_outdoor",
                "cameraChannel": "",
                "stationArea": "枢纽户外全域",
                "children": []
            },
            {
                "label": "坝基监测网",
                "deviceId": "EQ‑005‑02",
                "deviceType": "水工设备",
                "threeMeshName": "under_grounding_grid",
                "cameraChannel": "",
                "stationArea": "枢纽户外全域",
                "children": []
            },
            {
                "label": "渗压计组",
                "deviceId": "EQ‑005‑03",
                "deviceType": "水工设备",
                "threeMeshName": "zno_surge_arrestor",
                "cameraChannel": "",
                "stationArea": "枢纽户外全域",
                "children": []
            }
        ]
    },
    {
        "label": "自动化测控",
        "deviceId": "AF‑001",
        "deviceType": "监测设备",
        "threeMeshName": "measure_control_device_area",
        "cameraChannel": "",
        "stationArea": "中控室",
        "children": [
            {
                "label": "闸门现地控制单元",
                "deviceId": "AF‑001‑01",
                "deviceType": "监测设备",
                "threeMeshName": "protect_control_unit",
                "cameraChannel": "",
                "stationArea": "中控室",
                "children": []
            },
            {
                "label": "水情遥测终端",
                "deviceId": "AF‑001‑02",
                "deviceType": "监测设备",
                "threeMeshName": "telecontrol_comm_device",
                "cameraChannel": "",
                "stationArea": "中控室",
                "children": []
            },
            {
                "label": "水量计量柜",
                "deviceId": "AF‑001‑03",
                "deviceType": "监测设备",
                "threeMeshName": "electric_meter_cabinet",
                "cameraChannel": "",
                "stationArea": "中控室",
                "children": []
            },
            {
                "label": "事故记录装置",
                "deviceId": "AF‑001‑04",
                "deviceType": "监测设备",
                "threeMeshName": "fault_recorder_device",
                "cameraChannel": "",
                "stationArea": "中控室",
                "children": []
            }
        ]
    },
    {
        "label": "厂用电系统",
        "deviceId": "AF‑002",
        "deviceType": "监测设备",
        "threeMeshName": "station_power_supply_area",
        "cameraChannel": "",
        "stationArea": "电源室",
        "children": [
            {
                "label": "直流电源蓄电池组",
                "deviceId": "AF‑002‑01",
                "deviceType": "监测设备",
                "threeMeshName": "dc_battery_group",
                "cameraChannel": "",
                "stationArea": "电源室",
                "children": []
            },
            {
                "label": "UPS不间断电源",
                "deviceId": "AF‑002‑02",
                "deviceType": "监测设备",
                "threeMeshName": "ups_power_device",
                "cameraChannel": "",
                "stationArea": "电源室",
                "children": []
            },
            {
                "label": "厂用低压配电柜",
                "deviceId": "AF‑002‑03",
                "deviceType": "监测设备",
                "threeMeshName": "low_voltage_power_cabinet",
                "cameraChannel": "",
                "stationArea": "电源室",
                "children": []
            }
        ]
    },
    {
        "label": "水环境监测",
        "deviceId": "AF‑003",
        "deviceType": "监测设备",
        "threeMeshName": "env_sensor_group",
        "cameraChannel": "",
        "stationArea": "厂房区域",
        "children": [
            {
                "label": "廊道温湿度传感器",
                "deviceId": "AF‑003‑01",
                "deviceType": "监测设备",
                "threeMeshName": "temp_humidity_sensor",
                "cameraChannel": "",
                "stationArea": "厂房区域",
                "children": []
            },
            {
                "label": "廊道烟感探测器",
                "deviceId": "AF‑003‑02",
                "deviceType": "监测设备",
                "threeMeshName": "smoke_detector",
                "cameraChannel": "",
                "stationArea": "厂房区域",
                "children": []
            },
            {
                "label": "集水井水位计",
                "deviceId": "AF‑003‑03",
                "deviceType": "监测设备",
                "threeMeshName": "water_leak_sensor",
                "cameraChannel": "",
                "stationArea": "灌浆廊道",
                "children": []
            },
            {
                "label": "廊道风机、除湿机",
                "deviceId": "AF‑003‑04",
                "deviceType": "监测设备",
                "threeMeshName": "fan_dehumidifier",
                "cameraChannel": "",
                "stationArea": "渗漏集水井",
                "children": []
            }
        ]
    },
    {
        "label": "安防附属设备",
        "deviceId": "AF‑004",
        "deviceType": "监测设备",
        "threeMeshName": "security_aux_device",
        "cameraChannel": "",
        "stationArea": "枢纽全域",
        "children": [
            {
                "label": "门禁控制器",
                "deviceId": "AF‑004‑01",
                "deviceType": "监测设备",
                "threeMeshName": "access_control_device",
                "cameraChannel": "",
                "stationArea": "中控室入口",
                "children": []
            },
            {
                "label": "声光报警器",
                "deviceId": "AF‑004‑02",
                "deviceType": "监测设备",
                "threeMeshName": "sound_light_alarm",
                "cameraChannel": "",
                "stationArea": "坝面区域",
                "children": []
            },
            {
                "label": "红外入侵探测器",
                "deviceId": "AF‑004‑03",
                "deviceType": "监测设备",
                "threeMeshName": "infrared_alarm_sensor",
                "cameraChannel": "",
                "stationArea": "围墙周界",
                "children": []
            }
        ]
    },
    {
        "label": "坝区视频监控",
        "deviceId": "CAM‑001",
        "deviceType": "监控摄像头",
        "threeMeshName": "camera_group_outdoor_high_volt",
        "cameraChannel": "",
        "stationArea": "大坝坝区",
        "children": [
            {
                "label": "1号机组球机",
                "deviceId": "CAM‑001‑01",
                "deviceType": "监控摄像头",
                "threeMeshName": "ptz_cam_transformer01",
                "cameraChannel": "rtsp://192.168.1.101:554/stream",
                "stationArea": "大坝坝区",
                "children": []
            },
            {
                "label": "进水口枪机",
                "deviceId": "CAM‑001‑02",
                "deviceType": "监控摄像头",
                "threeMeshName": "gun_cam_incoming_interval",
                "cameraChannel": "rtsp://192.168.1.102:554/stream",
                "stationArea": "进水口区域",
                "children": []
            },
            {
                "label": "输水洞全景摄像头",
                "deviceId": "CAM‑001‑03",
                "deviceType": "监控摄像头",
                "threeMeshName": "panorama_cam_busbar",
                "cameraChannel": "rtsp://192.168.1.103:554/stream",
                "stationArea": "输水洞区域",
                "children": []
            }
        ]
    },
    {
        "label": "厂房室内监控",
        "deviceId": "CAM‑002",
        "deviceType": "监控摄像头",
        "threeMeshName": "camera_high_voltage_room",
        "cameraChannel": "",
        "stationArea": "主厂房",
        "children": [
            {
                "label": "主厂房全景枪机",
                "deviceId": "CAM‑002‑01",
                "deviceType": "监控摄像头",
                "threeMeshName": "gun_cam_kv10_room",
                "cameraChannel": "rtsp://192.168.1.104:554/stream",
                "stationArea": "主厂房",
                "children": []
            },
            {
                "label": "机组层通道半球",
                "deviceId": "CAM‑002‑02",
                "deviceType": "监控摄像头",
                "threeMeshName": "dome_cabinet_passage",
                "cameraChannel": "rtsp://192.168.1.105:554/stream",
                "stationArea": "主厂房",
                "children": []
            },
            {
                "label": "集水井监控探头",
                "deviceId": "CAM‑002‑03",
                "deviceType": "监控摄像头",
                "threeMeshName": "cam_capacitor_room",
                "cameraChannel": "rtsp://192.168.1.106:554/stream",
                "stationArea": "渗漏集水井",
                "children": []
            }
        ]
    },
    {
        "label": "中控室、二次设备间",
        "deviceId": "CAM‑003",
        "deviceType": "监控摄像头",
        "threeMeshName": "camera_secondary_device_room",
        "cameraChannel": "",
        "stationArea": "中控室",
        "children": [
            {
                "label": "中控室摄像头",
                "deviceId": "CAM‑003‑01",
                "deviceType": "监控摄像头",
                "threeMeshName": "cam_protect_device_room",
                "cameraChannel": "rtsp://192.168.1.107:554/stream",
                "stationArea": "中控室",
                "children": []
            },
            {
                "label": "电源室监控",
                "deviceId": "CAM‑003‑02",
                "deviceType": "监控摄像头",
                "threeMeshName": "cam_dc_battery_room",
                "cameraChannel": "rtsp://192.168.1.108:554/stream",
                "stationArea": "电源室",
                "children": []
            },
            {
                "label": "中控操作台摄像",
                "deviceId": "CAM‑003‑03",
                "deviceType": "监控摄像头",
                "threeMeshName": "cam_main_control_desk",
                "cameraChannel": "rtsp://192.168.1.109:554/stream",
                "stationArea": "主控室",
                "children": []
            }
        ]
    },
    {
        "label": "枢纽周界",
        "deviceId": "CAM‑004",
        "deviceType": "监控摄像头",
        "threeMeshName": "camera_station_perimeter",
        "cameraChannel": "",
        "stationArea": "围墙周界",
        "children": [
            {
                "label": "枢纽大门摄像头",
                "deviceId": "CAM‑004‑01",
                "deviceType": "监控摄像头",
                "threeMeshName": "cam_gate_entrance",
                "cameraChannel": "rtsp://192.168.1.110:554/stream",
                "stationArea": "枢纽大门",
                "children": []
            },
            {
                "label": "围墙周界球机",
                "deviceId": "CAM‑004‑02",
                "deviceType": "监控摄像头",
                "threeMeshName": "ptz_cam_wall_perimeter",
                "cameraChannel": "rtsp://192.168.1.111:554/stream",
                "stationArea": "围墙周界",
                "children": []
            },
            {
                "label": "廊道监测相机",
                "deviceId": "CAM‑004‑03",
                "deviceType": "监控摄像头",
                "threeMeshName": "cam_underground_cable_trench",
                "cameraChannel": "rtsp://192.168.1.112:554/stream",
                "stationArea": "灌浆廊道",
                "children": []
            }
        ]
    }
];
