/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 * 
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * The MIT License (MIT)
 *
 * Copyright (c) 2019 Ha Thach (tinyusb.org)
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 */

#include <string.h>
#include "core/utils.h"
#include "interfaces/platform.h"
#include "tusb.h"
#include "usb.h"

/*
 * USB IDs the radio reports, unless the MCU or the build sets others. The
 * default is ST's Virtual COM Port, which the STM32F4 radios have always
 * reported: host tools such as qdmr recognise them by it.
 */
#ifndef CONFIG_USB_VID
#define CONFIG_USB_VID 0x0483
#endif

#ifndef CONFIG_USB_PID
#define CONFIG_USB_PID 0x5740
#endif

/** Longest string sent to the host, in characters. */
#define MAX_STRING_LEN 31

/** Language of the strings: English (United States). */
#define LANGUAGE_ID 0x0409

/** Endpoint addresses of the CDC-ACM port. */
enum endpointAddress {
    EP_CDC_NOTIFICATION = 0x81,
    EP_CDC_OUT = 0x02,
    EP_CDC_IN = 0x82,
};

/** Interface numbers. */
enum interfaceNumber {
    ITF_CDC = 0,
    ITF_CDC_DATA,
    ITF_COUNT,
};

/** Indexes of the string descriptors. */
enum stringIndex {
    STR_LANGUAGE = 0,
    STR_MANUFACTURER,
    STR_PRODUCT,
    STR_SERIAL,
    STR_CAT_PORT,
};

static const tusb_desc_device_t deviceDescriptor = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,

    // TUD_CDC_DESCRIPTOR groups the port's interfaces with an Interface
    // Association Descriptor, which a device announces with these values
    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,

    .idVendor = CONFIG_USB_VID,
    .idProduct = CONFIG_USB_PID,
    .bcdDevice = 0x0100,

    .iManufacturer = STR_MANUFACTURER,
    .iProduct = STR_PRODUCT,
    .iSerialNumber = STR_SERIAL,

    .bNumConfigurations = 1,
};

static const uint8_t configurationDescriptor[] = {
    // Configuration number, interface count, string index, total length,
    // attributes, power in mA
    TUD_CONFIG_DESCRIPTOR(1, ITF_COUNT, 0,
                          TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN, 0x00, 100),

    // Interface number, string index, notification endpoint and its size,
    // data endpoints and their size
    TUD_CDC_DESCRIPTOR(ITF_CDC, STR_CAT_PORT, EP_CDC_NOTIFICATION, 8,
                       EP_CDC_OUT, EP_CDC_IN, 64),
};

/** String descriptor being sent: a header, then UTF-16 characters. */
static uint16_t stringDescriptor[1 + MAX_STRING_LEN];

/**
 * Copy an ASCII string into the string descriptor.
 *
 * @param str: the string, cut to maxLen characters.
 * @param maxLen: most characters to copy, up to MAX_STRING_LEN.
 * @return number of characters copied.
 */
static size_t copyString(const char *str, size_t maxLen)
{
    const size_t len = strnlen(str, maxLen);

    for (size_t i = 0; i < len; i++)
        stringDescriptor[1 + i] = str[i];

    return len;
}

/**
 * Write the MCU's unique ID into the string descriptor, in hexadecimal.
 *
 * @return number of characters written.
 */
static size_t copySerial(void)
{
    static const char hexDigits[] = "0123456789ABCDEF";
    uint32_t id[USB_UNIQUE_ID_WORDS];
    size_t len = 0;

    usb_getUniqueId(id);
    for (size_t i = 0; i < ARRAY_SIZE(id); i++) {
        for (size_t digit = 0; digit < (2 * sizeof(id[i])); digit++) {
            stringDescriptor[1 + len] = hexDigits[id[i] >> 28];
            id[i] <<= 4;
            len++;
        }
    }

    return len;
}

/*
 * TinyUSB callbacks: the host asks for a descriptor. What they return must
 * stay valid until it has been sent.
 */

const uint8_t *tud_descriptor_device_cb(void)
{
    return (const uint8_t *)&deviceDescriptor;
}

const uint8_t *tud_descriptor_configuration_cb(uint8_t index)
{
    (void)index;

    return configurationDescriptor;
}

const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    size_t len;

    (void)langid;

    switch (index) {
        case STR_LANGUAGE:
            stringDescriptor[1] = LANGUAGE_ID;
            len = 1;
            break;

        case STR_MANUFACTURER:
            len = copyString("OpenRTX", MAX_STRING_LEN);
            break;

        case STR_PRODUCT:
            len = copyString(platform_getHwInfo()->name,
                             sizeof(platform_getHwInfo()->name));
            // The MD-9600 reads its name only once switched on
            if (len == 0)
                len = copyString("OpenRTX", MAX_STRING_LEN);
            break;

        case STR_SERIAL:
            len = copySerial();
            break;

        case STR_CAT_PORT:
            len = copyString("OpenRTX CAT", MAX_STRING_LEN);
            break;

        default:
            return NULL;
    }

    // The header holds the length in bytes, itself included, and the type
    const size_t size = sizeof(uint16_t) * (1 + len);
    stringDescriptor[0] = (TUSB_DESC_STRING << 8) | size;

    return stringDescriptor;
}
