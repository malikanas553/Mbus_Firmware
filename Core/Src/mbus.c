/*
 * mbus.c
 *
 *  Created on: May 16, 2026
 *      Author: LightStore
 */
#include "mbus.h"
#include "usart.h"





static mbus_short_frame_t InitFrame =
{
		.bytes =
		{
				.start_byte    = MBUS_SHORT_START_BYTE,
				.control_field = MBUS_C_INIT,
				.address       = MBUS_METER_ADDRESS,
				.checksum      = (MBUS_C_INIT + MBUS_METER_ADDRESS) & 0xFF,
				.stop_byte     = MBUS_STOP_BYTE
		}
};

static mbus_short_frame_t RequestDataFrame =
{
		.bytes =
		{
				.start_byte    = MBUS_SHORT_START_BYTE,
				.control_field = MBUS_C_REQUEST_DATA,
				.address       = MBUS_METER_ADDRESS,
				.checksum      = (MBUS_C_REQUEST_DATA + MBUS_METER_ADDRESS) & 0xFF,
				.stop_byte     = MBUS_STOP_BYTE
		}
};

mbus_short_frame_t UserShortFrameCommand =
{
		.bytes =
		{
				.start_byte    = 0,
		}
};
mbus_long_frame_t UserLongFrameCommand =
{
	   .length = 0
};

static mbus_status_t mbus_receive_byte(uint8_t *byte, uint32_t frame_start_time,uint32_t timeout)
{

	if (HAL_UART_Receive(&huart1, byte, 1, timeout) == HAL_OK)
		{
		if ((HAL_GetTick() - frame_start_time) > MBUS_FRAME_TIMEOUT_MS)
		{
			return MBUS_ERR_FRAME_TIMEOUT;
		}
			return MBUS_OK;
		}else
		{
			return (timeout == MBUS_BYTE_TIMEOUT_MS)? MBUS_ERR_BYTE_TIMEOUT:MBUS_ERR_FRAME_TIMEOUT;
		}
}
mbus_status_t mbus_init(void)
{
	uint8_t byte;
	mbus_status_t status;
	uint32_t frame_start;
	HAL_StatusTypeDef hal_status;

	/* Step 1: Initialize Communication (SND_NKE) */
	hal_status = HAL_UART_Transmit(&huart1, InitFrame.frame, sizeof(InitFrame.frame), MBUS_FRAME_TIMEOUT_MS);
	if ( hal_status != HAL_OK)
	{
		return (hal_status == HAL_TIMEOUT)? MBUS_ERR_FRAME_TIMEOUT:MBUS_ERR_UART;
	}

	frame_start = HAL_GetTick();
	status = mbus_receive_byte(&byte, frame_start, MBUS_FRAME_TIMEOUT_MS);
	if (status != MBUS_OK) return status;
	
	if (byte != MBUS_ACK_BYTE) return MBUS_ERR_FRAME_FORMAT;
	
	return MBUS_OK;
}

mbus_status_t m_bus_get_energy(uint32_t *energy)
{
	mbus_status_t status;
	uint32_t frame_start;
	mbus_long_frame_t response_frame;


	
	if (UserShortFrameCommand.bytes.start_byte == 0)
	{
		/* Request Data (REQ_UD2) */
       if (HAL_UART_Transmit(&huart1, RequestDataFrame.frame, sizeof(RequestDataFrame.frame), MBUS_FRAME_TIMEOUT_MS) != HAL_OK)
	    {
		    return MBUS_ERR_UART;
	    }
	}else
	{
        /* User Short Frame Command */
		if (!MBUS_VALIDATE_CONTROL_FIELD(UserShortFrameCommand.bytes.control_field))
		{
			return MBUS_ERR_FRAME_FORMAT;
		}
		if (HAL_UART_Transmit(&huart1, UserShortFrameCommand.frame, sizeof(UserShortFrameCommand.frame), MBUS_FRAME_TIMEOUT_MS) != HAL_OK)
	    {
		    return MBUS_ERR_UART;
	    }
	}
	
  
	frame_start = HAL_GetTick();
	
	/* Read Long Frame Header: 68 L1 L2 68 */
	for (int i = 0; i < 4; i++) {
		uint32_t current_timeout = (i == 0) ? MBUS_FRAME_TIMEOUT_MS : MBUS_BYTE_TIMEOUT_MS;
		status = mbus_receive_byte(&response_frame.buffer[i], frame_start, current_timeout);
		if (status != MBUS_OK) return status;
	}

	if (response_frame.buffer[MBUS_LF_START1_INDEX] != MBUS_LONG_START_BYTE || 
	    response_frame.buffer[MBUS_LF_START2_INDEX] != MBUS_LONG_START_BYTE || 
	    response_frame.buffer[MBUS_LF_LENGTH1_INDEX] != response_frame.buffer[MBUS_LF_LENGTH2_INDEX]) {
		return MBUS_ERR_FRAME_FORMAT;
	}

	response_frame.length = response_frame.buffer[MBUS_LF_LENGTH1_INDEX];
	uint8_t L = response_frame.length;
	if (L > (MBUS_MAX_FRAME_SIZE - 6)) {
		return MBUS_ERR_FRAME_FORMAT;
	}

	uint8_t calculated_checksum = 0;
	
	/* Read Payload*/
	for (int i = 0; i < (L+2); i++) { /*L+2 for Stop byte and Checksum after finishing the payload*/
		status = mbus_receive_byte(&response_frame.buffer[MBUS_LF_CONTROL_INDEX + i], frame_start, MBUS_BYTE_TIMEOUT_MS);
		if (status != MBUS_OK) return status;
		if(i < L)
		{
		calculated_checksum += response_frame.buffer[MBUS_LF_CONTROL_INDEX + i];
		}
	}
		
	/* Validate Stop Byte and Checksum */
	if (response_frame.buffer[MBUS_LF_STOP_INDEX(L)] != MBUS_STOP_BYTE) return MBUS_ERR_FRAME_FORMAT;
	if (response_frame.buffer[MBUS_LF_CHECKSUM_INDEX(L)] != calculated_checksum) return MBUS_ERR_CHECKSUM;
	
	/* Validate Control and CI */
	if (response_frame.buffer[MBUS_LF_CONTROL_INDEX] != MBUS_C_LF_METER_RESPONSE || 
	    response_frame.buffer[MBUS_LF_CI_INDEX] != MBUS_CI_RESPONSE_DATA) return MBUS_ERR_FRAME_FORMAT;
	
	/* Parse Payload (starting at MBUS_LF_DATA_INDEX) */
	    uint8_t idx = MBUS_LF_DATA_INDEX;
		if (response_frame.buffer[idx] == MBUS_DIF_32BIT_INT && response_frame.buffer[idx+1] == MBUS_VIF_ENERGY_WH)
		 {
			*energy = ((uint32_t)response_frame.buffer[idx+2]) |
			          ((uint32_t)response_frame.buffer[idx+3] << 8) |
			          ((uint32_t)response_frame.buffer[idx+4] << 16) |
			          ((uint32_t)response_frame.buffer[idx+5] << 24);
		
		}else
		{
			return MBUS_ERR_FRAME_FORMAT;
		}
	

	return MBUS_OK;
}

void mbus_build_short_frame(uint8_t control, uint8_t address)
{
	UserShortFrameCommand.bytes.start_byte = MBUS_SHORT_START_BYTE;
	UserShortFrameCommand.bytes.control_field = control;
	UserShortFrameCommand.bytes.address = address;
	UserShortFrameCommand.bytes.checksum = (control + address) & 0xFF;
	UserShortFrameCommand.bytes.stop_byte = MBUS_STOP_BYTE;
}

void mbus_build_long_frame(uint8_t control, uint8_t address, uint8_t ci, const uint8_t *payload, uint8_t payload_len)
{
	uint8_t L = 3 + payload_len; // C + A + CI + payload_len
	UserLongFrameCommand.buffer[MBUS_LF_START1_INDEX] = MBUS_LONG_START_BYTE;
	UserLongFrameCommand.buffer[MBUS_LF_LENGTH1_INDEX] = L;
	UserLongFrameCommand.buffer[MBUS_LF_LENGTH2_INDEX] = L;
	UserLongFrameCommand.buffer[MBUS_LF_START2_INDEX] = MBUS_LONG_START_BYTE;
	UserLongFrameCommand.buffer[MBUS_LF_CONTROL_INDEX] = control;
	UserLongFrameCommand.buffer[MBUS_LF_ADDRESS_INDEX] = address;
	UserLongFrameCommand.buffer[MBUS_LF_CI_INDEX] = ci;

	// Copy payload if it exists
	if (payload != NULL && payload_len > 0)
	{
		for (uint8_t i = 0; i < payload_len; i++)
		{
		   UserLongFrameCommand.buffer[MBUS_LF_DATA_INDEX + i] = payload[i];
		}
	}

	// Calculate checksum starting from Control field
	uint8_t checksum = 0;
	for (uint8_t i = 0; i < L; i++)
	{
		checksum += UserLongFrameCommand.buffer[MBUS_LF_CONTROL_INDEX + i];
	}

	UserLongFrameCommand.buffer[MBUS_LF_CHECKSUM_INDEX(L)] = checksum;
	UserLongFrameCommand.buffer[MBUS_LF_STOP_INDEX(L)] = MBUS_STOP_BYTE;
	UserLongFrameCommand.length = MBUS_LF_TOTAL_SIZE(L);
}
