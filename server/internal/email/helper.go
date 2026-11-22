package email

import (
	"github.com/aws/aws-sdk-go-v2/service/ses"
	"github.com/aws/aws-sdk-go-v2/service/ses/types"
)

func CreateMessage(subject string, html, plain string, to string) *ses.SendEmailInput {
	if html == "" {
		html = plain
	}

	return &ses.SendEmailInput{
		Source: &Sender,
		Destination: &types.Destination{
			ToAddresses: []string{to},
		},
		Message: &types.Message{
			Body: &types.Body{
				Html: &types.Content{
					Data:    &html,
					Charset: &Charset,
				},
				Text: &types.Content{
					Data:    &plain,
					Charset: &Charset,
				},
			},
			Subject: &types.Content{
				Data:    &subject,
				Charset: &Charset,
			},
		},
	}
}
