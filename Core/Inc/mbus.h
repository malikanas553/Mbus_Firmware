#ifndef INC_MBUS_H_
#define INC_MBUS_H_

#include <stdint.h>
#include <stdbool.h>

/* General bytes */
#define MBUS_ACK_BYTE              0xE5
#define MBUS_STOP_BYTE             0x16

#define MBUS_SHORT_START_BYTE      0x10
#define MBUS_LONG_START_BYTE       0x68

#define MBUS_METER_ADDRESS         0x01

/* Control field */
#define MBUS_C_INIT                0x40
#define MBUS_C_REQUEST_DATA        0x5B
#define MBUS_C_LONG_COMMAND        0x73
#define MBUS_C_LF_METER_RESPONSE   0x08

/* Control Information */
#define MBUS_CI_RESPONSE_DATA      0x72

/* Data/Value Information Fields */
#define MBUS_DIF_32BIT_INT         0x04
#define MBUS_VIF_ENERGY_WH         0x03

/* Timeout definitions */
#define MBUS_FRAME_TIMEOUT_MS      350U
#define MBUS_BYTE_TIMEOUT_MS       20U

/* Frame sizes */
#define MBUS_SHORT_FRAME_SIZE      5U
#define MBUS_MAX_FRAME_SIZE        255U

/* Long frame fixed indexes */
#define MBUS_LF_START1_INDEX       0U
#define MBUS_LF_LENGTH1_INDEX      1U
#define MBUS_LF_LENGTH2_INDEX      2U
#define MBUS_LF_START2_INDEX       3U
#define MBUS_LF_CONTROL_INDEX      4U
#define MBUS_LF_ADDRESS_INDEX      5U
#define MBUS_LF_CI_INDEX           6U
#define MBUS_LF_DATA_INDEX         7U

/* Dynamic indexes */
#define MBUS_LF_CHECKSUM_INDEX(L)  (4U + (L))
#define MBUS_LF_STOP_INDEX(L)      (5U + (L))
#define MBUS_LF_TOTAL_SIZE(L)      (6U + (L))


/*Validation macros*/
#define MBUS_VALIDATE_CONTROL_FIELD(byte)   (byte == (MBUS_C_REQUEST_DATA))

typedef union
{
	uint8_t frame[MBUS_SHORT_FRAME_SIZE];

	struct
	{
		uint8_t start_byte;
		uint8_t control_field;
		uint8_t address;
		uint8_t checksum;
		uint8_t stop_byte;
	} bytes;

} mbus_short_frame_t;

typedef struct
{
	uint8_t buffer[MBUS_MAX_FRAME_SIZE];
	uint16_t length;

} mbus_long_frame_t;

typedef enum 
{
	MBUS_OK = 0,
	MBUS_ERR_BYTE_TIMEOUT,
	MBUS_ERR_FRAME_TIMEOUT,
	MBUS_ERR_CHECKSUM,
	MBUS_ERR_FRAME_FORMAT,
	MBUS_ERR_UART,
} mbus_status_t;


extern mbus_short_frame_t UserShortFrameCommand;
extern mbus_long_frame_t UserLongFrameCommand;

mbus_status_t mbus_init(void);
mbus_status_t m_bus_get_energy(uint32_t *energy);

void mbus_build_short_frame(uint8_t control, uint8_t address);
void mbus_build_long_frame(uint8_t control, uint8_t address, uint8_t ci, const uint8_t *payload, uint8_t payload_len);

#endif /* INC_MBUS_H_ */
